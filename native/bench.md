# Wired receiver bench guide

Everything below runs off the car. This guide describes the in-memory test. See the [separate optional Windows phone check](../docs/phone-check.txt) for a real protocol query. The USB calls use memory fixtures. OpenSSL secures the two local endpoints. The optional media check uses FFmpeg. Nothing here makes a physical display or Bluetooth connection. The [live Windows launcher](../docs/live.md) uses Google’s desktop receiver independently of this native code.

## What a successful exchange means

Run `make -C native test tls-test` on a POSIX build machine with OpenSSL 3 development files. See [build requirements](README.md#tests-and-build-limits). The [integration test](tls/tests/handshake_test.c) runs both ends in one process.

1. Exercise the USB mode change, re-enumeration, endpoint selection and version 1.6 exchange with test callbacks.
2. Open a fresh client with a private test root and identity. The TLS client requires the test server's chain and exact DNS subject alternative name. The server independently verifies the client. Missing client authentication, the wrong name or an unknown issuer ends the exchange.
3. Exchange unencrypted control frames on channel zero with flags 0x03, a two-byte big-endian length and the two-byte handshake message ID 0x0003. OpenSSL processes the enclosed TLS bytes. Partial reads are accumulated. A partial write, an extra message in the same read or a change of device ends the attempt.
4. The handshake-only entry point stops here. The separate off-screen video exchange continues through discovery and a bounded video session. Both retire the client, clear their workspace and stop the wired session on return. The caller destroys the TLS object and releases its own transport resources.

The experiment offers 1.6 and accepts plain 1.6 or 1.7 responses without extensions and uses TLS 1.2 with a dedicated test authority. The handshake allows frames up to 16 KiB including the header, 64 inbound messages and 256 KiB of peer handshake data. The five-second budget starts at the version response and also covers any video transaction. These are local test limits. DNS identity checking and the chosen TLS profile are bench assumptions. They do not establish the Google or phone trust requirements. The version-only QNX wrapper retires its binding immediately. The separate video wrapper keeps one fresh binding for the full transaction on an isolated bench. Tests substitute the driver and never open actual USB endpoints.

The 22 integration cases include whole and byte-split exchanges, disconnects, malformed framing, refusal of an unknown issuer, a missed deadline and invalid order. Additional [client tests](tls/tests/client_test.c) cover incorrect names, one-way handshakes and invalid keys. Test material is generated for each run. Never add real certificates, private keys or captured phone data here.

[Community tests on other hardware](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/blob/main/milestone-7/readme.md) report 1.7 replies to a 1.6 offer. The app version cannot predict a specific wire reply. Unknown extensions stop the experiment before TLS.

See the community [framing reference](https://github.com/JanRi3D/OpenAuto/blob/main/docs/protocol-reference.md), [handshake notes](https://github.com/mrmees/open-android-auto/blob/main/docs/interactions/02-version-ssl-auth.md) and OpenSSL documentation for [peer verification](https://docs.openssl.org/3.0/man3/SSL_CTX_set_verify/) and [name checks](https://docs.openssl.org/3.0/man3/SSL_set1_host/). Community reports cannot establish device compatibility.

## Encrypted video test

Run the following from the repository root with OpenSSL 3 development files, Python 3 and FFmpeg with libx264 installed.

```sh
EV_VIDEO_PATTERN=1 make -C native tls-test
```

The [test peer](tls/tests/stream_test.c) replies with protocol 1.7, status zero and no extension. It uses generated certificates and the OpenSSL server API directly. The [receiver](tls/stream.c) runs on the other side of the in-memory transport. Nothing connects to a phone, BMW, network or physical display during this test.

1. Both TLS endpoints complete the handshake. Only then can the receiver send the eight-byte plaintext authentication-complete indication. Service discovery and subsequent video messages travel inside encrypted TLS records. The test server verifies every expected response.
2. The [discovery parser](discovery.c) validates the six supported optional fields without storing identities. It offers only channel 3, a provisional H.264 profile with 1280 × 720 coded pixels, 240 total vertical margin pixels, 160 dpi and frame-rate enum 1. The [AASDK definition](https://github.com/f1xpl/aasdk/blob/9ee5283245a630afce3a441696b9dde484ecbcd9/aasdk_proto/VideoFPSEnum.proto) uses this value for 30 fps. It remains a test assumption.
3. The peer opens the video channel, selects configuration zero and starts a positive session. Focus refers only to an off-screen consumer. [The video handler](video.c) checks the message sequence, timestamps and Annex B boundaries. It acknowledges the correct session only after the consumer accepts the data and the connection and deadline checks pass. A successful stop requires a timed coded slice.
4. FFmpeg creates a moving sequence with 30 pictures. Each contains a 1280 × 480 active image inside a 1280 × 720 coded frame. The peer sends one timed access unit per message, splitting large units over multiple encrypted records. Each acknowledgement permits the next picture. The test repeats via the [candidate QNX transport](qnx/video.c) with a driver double, checks the recovered bitstream and compares 27,648,000 visible I420 bytes with FFmpeg's reference crop. Temporary video and identities are deleted on exit.

### Decode as frames arrive

With pkg-config and the libavcodec and libavutil development headers installed, run `EV_INLINE_AVC=1 make -C native tls-test`. This includes the preceding checks. The native [decoder](codec/avc.c) processes each picture at the receiving end of the encrypted session, before its acknowledgement. The display callback receives borrowed planes via [output.c](output.c), with explicit per-plane byte counts and strides. No physical layer or real display is used. The independent FFmpeg reference must match every visible pixel.

- The software decoder accepts progressive 1280 × 720 H.264 with 8-bit I420 output, one complete picture per timed access unit, increasing timestamps and no delayed or reordered pictures. An initial IDR requires parameter sets, either inline or in a single earlier untimed SPS/PPS message. Hardware decoding, pixel conversion and scaling remain outside this adapter.
- The test host supplies fresh synthetic grants. Six interrupted sessions inject camera, reverse, warning, stale evidence, a changed surface or a renderer failure on frame 12. The host must release once, with only the preceding 11 frames accepted and acknowledged. Eight additional cases exercise separate configuration, invalid ordering, resolution, duplicate timestamps and terminal state.
- The optional QNX path runs 22 checks for revoked access, stale attachments, replaced resources and transfer failures. The driver, clock and authority are test fixtures. A one-second source sequence cannot establish a sustained playback rate or a deadline on target hardware.

**Limits.** The bench requires one TLS 1.2 AES-GCM application record per encrypted frame. It checks the external channel, flags, first-fragment length and ordering separately. Those frame headers are outside TLS. Video messages are limited to 256 KiB including the message ID and timestamp. The application phase accepts at most 128 records and 4,096 reads. The caller allocates the workspace outside the thread stack. A stop rejects already-buffered trailing bytes. There is no attempt to wait for later traffic. No continuous playback, phone credentials, real USB timing, on-device decoder, BMW focus grant, audio or controls are tested here.

The 21 encrypted scenarios include split and combined reads, fragmented video, an untrusted server, changed attachment, timeouts, malformed requests, data corruption in the final fragment, a refusal by the consumer and a short acknowledgement write. Additional TLS tests check replay, truncation, record size and integrity. The [community protocol reference](https://github.com/JanRi3D/OpenAuto/blob/main/docs/protocol-reference.md) informs message and field choices. An independent compatible device still needs to verify interoperability.

## BMW display priority

The [presentation guard](presentation.h) is a library policy with no BMW event source or display driver. Default to the BMW UI. The factory compositor must retain independent control, including if the receiver crashes, hangs or ignores a request. Do not present a frame unless the host can ensure this.

- Initialise once with a synchronous release callback. A separate trusted host must supply the active connection identity, an authenticated projection service, confirmed video, display and input grants, audio focus, and independent all-clear signals for reverse gear, camera, parking, warnings and calls. Unknown means blocked. Never synthesise a signal from a phone version reply or from this bench handshake.
- Use one monotonic clock. Report the oldest underlying signal time, never the time a cached snapshot was read. Deliver interruptions immediately, tick the watchdog independently and recheck the ticket before presenting each queued frame, forwarding a control or playing audio. The 100 ms limit is a provisional test value. The guard has no background thread.
- On interruption the ticket becomes invalid before the host callback runs. That callback must hide the owned surface, drop outstanding work and return control and audio to BMW. A failed release or a clock fault latches the guard off. A separate OEM mechanism must handle loss of the process itself.
- Shifting out of reverse cannot establish that the camera has finished. Wait for camera, parking and warning clearance and a new display grant. Require a released button followed by a fresh selection. Reject all work tagged with the old ticket. Stop with the current time when shutting down.
- Keep Bluetooth calling under BMW control. The guard yields on an incoming or active call if the host supplies that event. No pairing, call routing or microphone integration exists in the library.

[Tests](tests/presentation_test.c) enumerate all 2,048 combinations of the eleven evidence bits and check delayed camera dismissal, uninitialised state, stale selections, withheld grants, clock faults, ticket reuse, changed connections and release failure. These tests cannot establish pre-emption on hardware.

## Widescreen layout

An 8.8-inch diagonal does not identify the drawable area. [BMW F30 training material, page 10 of the PDF](https://f30.bimmerpost.com/forums/attachment.php?attachmentid=883060&d=1372681974#page=10) provides a candidate 1280 × 480 example. [Google's video configuration notes](https://developer.android.com/training/cars/testing/dhu) describe symmetric margins. The following cases are synthetic.

| Supplied video | Confirmed area in test | Source rectangle | Destination rectangle |
| --- | --- | --- | --- |
| 1280 × 720 with 240 agreed vertical margin pixels | 1280 × 480 | 1280 × 480 at (0, 120) | 1280 × 480 at (0, 0) |
| 1280 × 720 with no agreed margins | 1280 × 480 | Entire frame | 852 × 480 at (214, 0) |

[Geometry tests](tests/viewport_test.c) include 57,600 combinations of aligned margins. Use only dimensions reported by a verified platform host and margins agreed during stream negotiation. Clear uncovered space on the owned surface. The off-screen output callback exposes the source and destination rectangles. The genuine BMW compositor, decoder interface and display timing remain unknown.

## Hardware acceptance remains blocked

A specialist needs a supported host interface, the matching QNX SDK, a separately recoverable ID4 bench and an authorised phone session. The bench must demonstrate real projection and independent factory control through reversing, camera linger, parking alerts, calls, loss of power, stalled video, sleep and restart. No test requires changing a vehicle. See the [owner notes](../docs/owner-testing.md).
