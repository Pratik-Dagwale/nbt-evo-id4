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

build_test() {
    name=$1
    shift
    # Intentional field splitting for user-supplied compiler options.
    # shellcheck disable=SC2086
    "${CC:-cc}" -std=c99 -Wall -Wextra -pedantic -Werror ${CFLAGS:--O2} \
        "$here/../client.c" "$@" "$here/$name.c" ${LDFLAGS:-} \
        -lssl -lcrypto -o "$name"
}

build_test client_test
build_test handshake_test "$here/../../aoa.c" "$here/../../wired.c" \
    "$here/../handshake.c"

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
