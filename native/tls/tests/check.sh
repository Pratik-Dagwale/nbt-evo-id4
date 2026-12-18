#!/bin/sh
# Isolated, throwaway PKI. No downloads and no persistent credentials.
set -eu
umask 077
here=$(CDPATH= cd -P "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/evtls.XXXXXXXXXX")
tmp=$(CDPATH= cd -P "$tmp" && pwd)
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' INT TERM HUP
cd "$tmp"
export TMPDIR="$tmp"
codec_libs=
if [ "${EV_INLINE_AVC:-0}" = 1 ]; then EV_VIDEO_PATTERN=1; fi

build_test() {
    output=$1
    name=$2
    shift 2
    # Intentional field splitting for user-supplied compiler options.
    # shellcheck disable=SC2086
    "${CC:-cc}" -std=c99 -Wall -Wextra -pedantic -Werror ${CFLAGS:--O2} \
        "$here/../client.c" "$@" "$here/$name.c" ${LDFLAGS:-} \
        -lssl -lcrypto ${codec_libs:-} -o "$output"
}

build_test client_test client_test
build_test handshake_test handshake_test "$here/../../aoa.c" "$here/../../wired.c" \
    "$here/../handshake.c"

native="$here/../.."
build_stream() {
    out=$1
    shift
    build_test "$out" stream_test "$@" "$native/aoa.c" "$native/wired.c" \
        "$here/../handshake.c" "$here/../stream.c" \
        "$native/discovery.c" "$native/video.c"
}
build_stream stream_test
build_qnx() {
    build_stream "$@" -D_POSIX_C_SOURCE=200809L -DEV_QNX_USB_TEST_ONLY \
    "$native/qnx/usb_io.c" "$native/qnx/receiver.c" "$native/qnx/video.c" \
    "$native/qnx/tests/video_test.c"
}
build_qnx qnx_stream_test

make_authority() {
    openssl req -config /dev/null -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 \
      -noenc -sha256 -days 1 -subj "/CN=$1 TLS test root" \
      -addext 'basicConstraints=critical,CA:TRUE,pathlen:0' \
      -addext 'subjectKeyIdentifier=hash' \
      -addext 'keyUsage=critical,keyCertSign,cRLSign' \
      -keyout "$1.key" -out "$1.pem"
}

make_leaf() {
    # Identical CN across all server certificates catches unintended CN fallback.
    openssl req -config /dev/null -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -noenc \
      -subj "/CN=bench.test" -keyout "$1.key" -out "$1.csr"
    {
        echo 'basicConstraints=critical,CA:FALSE'
        echo 'keyUsage=critical,digitalSignature'
        echo "extendedKeyUsage=$2"
        echo 'subjectKeyIdentifier=hash'
        echo 'authorityKeyIdentifier=keyid:always'
        if [ -n "$3" ]; then echo "subjectAltName=DNS:$3"; fi
    } > extensions
    openssl x509 -req -in "$1.csr" -CA ca.pem -CAkey ca.key -set_serial "$4" \
      -extfile extensions -out "$1.pem" -days 1 -sha256
}

make_authority ca
make_authority other
make_leaf server serverAuth bench.test 2
make_leaf client clientAuth receiver.test 3
make_leaf wildcard serverAuth '*.test' 4
make_leaf cnonly serverAuth '' 5
./client_test
./handshake_test
./stream_test
./qnx_stream_test
if [ "${EV_VIDEO_PATTERN:-0}" = 1 ]; then
    # Decode an entire moving GOP. Access-unit delimiters from x264 mark
    # independent media message boundaries without parsing slice syntax.
    ffmpeg -nostdin -v error -f lavfi -i 'testsrc2=size=1280x480:rate=30' \
        -vf 'pad=1280:720:0:120:black' -frames:v 30 -pix_fmt yuv420p \
        -c:v libx264 -threads 1 -preset ultrafast -crf 18 -tune zerolatency \
        -x264-params 'aud=1:keyint=30:scenecut=0' -f h264 pattern.264
    python3 - <<'PYCODE'
from pathlib import Path
marker = bytes.fromhex("0000000109")
head, *frames = Path("pattern.264").read_bytes().split(marker)
if head or len(frames) != 30 or not all(frames):
    raise SystemExit("Expected 30 complete x264 access units")
for index, frame in enumerate(frames):
    Path(f"frame-{index}.au").write_bytes(marker + frame)
# Save the initial SPS/PPS separately to exercise encoders that deliver
# configuration independently of the first timed IDR.
import re
first = marker + frames[0]
units = list(re.finditer(rb"\x00\x00(?:\x00)?\x01(.)", first, re.S))
if [u[1][0] & 31 for u in units[:3]] != [9, 7, 8] or len(units) < 4:
    raise SystemExit("Unexpected access unit layout")
a, b = units[1].start(), units[3].start()
Path("config.bin").write_bytes(first[a:b])
Path("idr.au").write_bytes(first[:a] + first[b:])
PYCODE
    ./stream_test --pattern
    cmp pattern.264 received.264
    rm received.264
    ./qnx_stream_test --pattern
    cmp pattern.264 received.264
    ffmpeg -nostdin -v error -xerror -f h264 -i pattern.264 \
        -vf 'crop=1280:480:0:120' -pix_fmt yuv420p -f rawvideo reference.yuv
    ffmpeg -nostdin -v error -xerror -f h264 -i received.264 \
        -pix_fmt yuv420p -f rawvideo decoded.yuv
    # shellcheck disable=SC2086
    "${CC:-cc}" -std=c99 -Wall -Wextra -pedantic -Werror ${CFLAGS:--O2} \
        "$native/output.c" "$native/presentation.c" "$native/viewport.c" \
        "$native/tests/output_test.c" ${LDFLAGS:-} -o output_test
    ./output_test --frames decoded.yuv visible.yuv
    test "$(wc -c < visible.yuv)" -eq 27648000
    cmp reference.yuv visible.yuv
    if [ "${EV_INLINE_AVC:-0}" = 1 ]; then
        codec_libs=$(pkg-config --libs libavcodec libavutil)
        codec_headers=$(pkg-config --cflags libavcodec libavutil)
        # shellcheck disable=SC2086
        build_qnx decode_stream_test -DEV_AVC_BENCH $codec_headers \
            "$native/codec/avc.c" "$native/output.c" "$native/presentation.c" "$native/viewport.c"
        ffmpeg -nostdin -v error -f lavfi -i 'testsrc2=size=640x360:rate=30' \
            -frames:v 1 -pix_fmt yuv420p -c:v libx264 -threads 1 -tune zerolatency -f h264 small.264
        ./decode_stream_test --pattern
        cmp pattern.264 received.264
        cmp reference.yuv inline.yuv
    fi
    echo 'All 30 cropped 1280 x 480 I420 frames matched FFmpeg byte for byte.'
fi
