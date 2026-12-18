# Wired Android Auto receiver for NBT Evo ID4

**In development. No installation or car-side test is available.** This C99 library aims to support wired projection without an external box. Its isolated video test exchanges messages over a memory-backed transport, verifies both temporary TLS identities and decodes a 30-frame H.264 test sequence into checked, off-screen image buffers. Authenticated phone streaming, the QNX driver and BMW interfaces remain unverified. No BMW credentials, Android Auto credentials or firmware are included.

The [bench guide](bench.md) separates the wired path from display ownership, explains the limited protocol subset and lists hardware work still required. Neither a successful version exchange nor a successful test handshake enables projection.

## Implemented path

| Source | Responsibility |
| --- | --- |
| [aoa.c](aoa.c) | Android Open Accessory (AOA) protocol 1 or 2 detection, indexed Android Auto dispatch strings and a single switch request on an explicitly selected phone. |
| [wired.c](wired.c) | Check re-enumeration on the same physical USB port with a fresh attachment identity, parse the active configuration, send a 1.6 version request, accumulate split reads and validate the phone response. |
| [phone/session.c](phone/session.c) and [phone/bridge.c](phone/bridge.c) | Optional Windows program for one protocol version request using a USB-only ADB forward to the Android Auto developer server. It uses the same encoder and parser, with no access to the car. |
| [tls/handshake.c](tls/handshake.c) and [tls/client.c](tls/client.c) | Accept bare 1.6 and 1.7 matches to a 1.6 offer. Authenticate the two OpenSSL 3 bench endpoints and protect application records. |
| [discovery.c](discovery.c) | Check the service request without logging or retaining phone fields. Offer a single widescreen test video channel. |
| [video.c](video.c) | Validate opening, configuration, start, Annex B payloads and stop. Send acknowledgements only for accepted data. |
| [tls/stream.c](tls/stream.c) | Combine the bounded handshake, encrypted negotiation and reassembly with an off-screen consumer. Both endpoints are local in the tests. |
| [presentation.c](presentation.c) | Reject unsafe or stale display evidence, revoke queued work and ask the host to give back display, input and sound. |
| [viewport.c](viewport.c) | Validate agreed video padding and calculate aspect-preserving rectangles for a confirmed drawing area. |
| [qnx/usb_io.c](qnx/usb_io.c) | Candidate QNX 6.5 USB DDK adapter for already-open endpoints. Uses synchronous requests, bounded timeouts, driver-owned communications memory and status checks. No driver takeover. |
| [qnx/receiver.c](qnx/receiver.c) | Tie an authorised QNX binding to the wired session, enforce endpoint agreement and buffer sizes, use a monotonic clock and retire each binding after one operation. |
| [qnx/video.c](qnx/video.c) | Keep a single authorised bulk binding through version, TLS, discovery and video on the development bench. Check the device and pipes around every transfer and delivery. |
| [codec/avc.c](codec/avc.c) | Optional FFmpeg software decoder for a narrow 720p H.264 stream. Check for a current output grant before decode and again before submission. |
| [output.c](output.c) | Check I420 or NV12 plane bounds, stride, grant, frame age and crop before calling a synchronous host consumer. |
| [live/main.c](live/main.c) | Separate Windows launcher for the [EV3 and EV2 tests](../docs/live.md). Google’s Desktop Head Unit handles the complete phone protocol. No native decoder or car access is involved. |

## Contract with the future platform host

Only an authorised, isolated development bench is in scope for the native USB receiver. The separate [phone test](../docs/phone-check.txt) uses a developer connection and never creates an accessory attachment or a TLS session. No program in this directory discovers devices, claims a car interface, disables another consumer, modifies the vehicle or provides a route to execute code on a stock unit.

- The host owns the USB stack, attachment tokens, explicit phone selection, permissions, hardware resources and cancellation. It must keep each handle valid during synchronous operations and ensure a change of device ends the session. A matching VID/PID or port alone is insufficient.
- Start a fresh `ev_wired` with `ev_wired_init`. The `ev_qnx_begin` wrapper calls `ev_wired_begin` using an exclusive control pipe. The initial control transfers can temporarily change the selected phone's USB mode. A pre-existing accessory session is rejected. A successful switch invalidates the old handle. No retries occur.
- For the new, independently verified phone attachment, the host supplies `ev_wired_attach` with the full active configuration. It accepts only the documented narrow subset in [aoa.h](aoa.h). Supported IDs are 18d1:2d00 and 18d1:2d01. Only the accessory interface is selected. No Android debugging interface is opened.
- The host supplies separately owned bulk pipes matching the validated endpoints, a driver transfer buffer of at least 4 KiB and a distinct 4 KiB application scratch buffer. `ev_qnx_version` performs one exchange and retires that binding. The host handles timeouts even when no attachment event arrives. There is no background timer.
- On a controlled bench with an authorised peer, choose [ev_qnx_video](qnx/video.h) in place of the version-only call. It requires a fresh bulk binding with at least 16 KiB of dedicated DDK memory, a separate heap-allocated stream workspace, a fresh test TLS client and a synchronous off-screen sink. A previous version-only call retires its binding. The video entry point also retires the binding on all exits.
- For the optional software path, [create the decoder](codec/avc.h) with a dedicated guard, a callback that supplies current host evidence and a synchronous, off-screen image consumer. Supply `ev_avc_sink` and its decoder as the sink and context. Finish only after a successful protocol stop. Always destroy the decoder and TLS client, retire driver resources safely and release outstanding grants. See the [in-process test](tls/tests/decoded.h) for simulated host events. Never substitute those events for a genuine platform grant.
- The 10-second re-enumeration budget includes pipe preparation. The 5-second version exchange budget spans all reads. Control requests have individual 1-second timeouts. These are project limits, not phone guarantees. The USB driver must enforce the requested bounds. A stopped session is terminal.
- A response must be a single plaintext control frame with message ID 2, major version 1 and success status. The reported minor version can differ. Optional trailing fields are counted without interpretation. The parser rejects multi-frame input, unexpected flags, bad lengths, reordered messages and frames flagged as encrypted in this phase.
- Call `ev_wired_stop` to clear local session state. This does not cancel pending transfers, free OS resources, restore firmware or reset a device. Handle retirement is described in [usb_io.h](qnx/usb_io.h). If completion is uncertain, the host must not recycle memory until the DDK is finished.

## Tests and build limits

On Windows 11 with x64 MinGW-w64 GCC and GNU ar, run `native\check.cmd` from the repo root to create `native\build\libevocore.a` and run seven portable tests. That library targets Windows and omits QNX and OpenSSL. A successful check makes no changes to the phone or car.

On a POSIX system use Make and GCC or Clang. The separate `tls-test` target requires the OpenSSL 3 command line, headers and libraries. It creates short-lived test identities in a private temporary directory and deletes the directory on exit. The ARM check needs Clang and readelf.

```sh
make -C native test tls-test
make -C native test tls-test CC=clang OUT=build/sanitized CFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined"
make -C native arm-check
```

For 30 generated H.264 frames and a reference crop comparison, install Python 3 and FFmpeg with libx264 and run `EV_VIDEO_PATTERN=1 make -C native tls-test`. To decode inside the stream callback too, install pkg-config and the FFmpeg 6.1 or 7.1 libavcodec and libavutil development files. Run `EV_INLINE_AVC=1 make -C native tls-test`. See the [encrypted video test](bench.md#encrypted-video-test).

The native receiver tests use memory fixtures. The optional Linux target `make -C native phone-test` requires Python 3, binds only loopback port 5277 and uses a fake USB bridge. Close conflicting developer tools first. They cover truncated USB descriptors, duplicate endpoints, short writes, refused phone versions, changed or stale attachments, clock failure, late replies and all 65,536 possible length values and 65,536 status values. The QNX adapter test uses a deliberately isolated driver double. The synthetic constants and structures cannot be used as SDK definitions. No test accesses a physical phone or car.

The ARM check requires Clang with an ARM backend and readelf. It compiles only the portable core into little-endian ARMv7 relocatable objects. These objects have no QNX binding. Windows CI also tests the portable core.

The separate `make -C native qnx-lib` target is intended for a licensed QNX development environment with the real USB DDK. It is unverified. The SDK must supply `qcc`, the actual headers and matching archiver. The candidate `gcc_ntoarmv7le` variant is configurable through `QNX_VARIANT`. The integrator must establish the correct ABI on the exact target first. This target builds only a static library. A future authorised platform host would also require the corresponding USB driver library.

The optional `qnx-video-lib` target adds the [QNX video entry point](qnx/video.c), TLS implementation and decoder in a separate `libevovideo.a`. It requires matching target OpenSSL 3 and FFmpeg headers. The host linker will also need `libevowire.a`, the target USB library, libssl, libcrypto, libavcodec, libavutil and their dependencies. No target libraries are distributed. This archive target has only been checked as a build recipe. Neither archive can be installed on a head unit.

## Remaining work

- Confirm the actual hardware revision, QNX SDK and USB stack against a matching, independently recoverable ID4 unit. Establish a supported platform integration path. There is no demonstrated native plug-in mechanism for this firmware here.
- Validate actual USB ownership, phone enumeration and clean device release on an isolated bench. Confirm the version exchange with an authorised phone before continuing.
- Establish a supported Android Auto trust and identity policy, authorised credentials, a compatible target TLS build and actual authentication. Validate the restricted service discovery and video negotiation against an authorised peer, then add the missing channels. Test identities cannot be used with a phone.
- Integrate the ID4 video decoder, display ownership, iDrive controls, microphone, audio mixing, call routing and priority for factory warnings and camera views. Validate factory behaviour, disconnects, sleep and recovery before any vehicle test.

## Evidence and engineering assumptions

- [Android Open Accessory 1.0](https://source.android.com/docs/core/interaction/accessories/aoa) and [2.0](https://source.android.com/docs/core/interaction/accessories/aoa2) describe the USB mode change. [Android accessory descriptors](https://android.googlesource.com/kernel/common/+/14bd0cc4ccbfed16cf76242e7100b843e0aa470d/drivers/usb/gadget/function/f_accessory.c) show the vendor interface layout.
- [OpenCarDev AASDK USB selection](https://github.com/opencardev/aasdk/blob/9bf6adf933665dee26532201719fac14a047ccf1/src/USB/AccessoryModeQueryFactory.cpp), [version constants](https://github.com/opencardev/aasdk/blob/9bf6adf933665dee26532201719fac14a047ccf1/include/aasdk/Version.hpp), [request layout](https://github.com/opencardev/aasdk/blob/9bf6adf933665dee26532201719fac14a047ccf1/src/Channel/Control/ControlServiceChannel.cpp) and [version response handling on ID6](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/blob/e9da2164dae20ac0306600ee33f622084f96ceaf/milestone-7/src/aa_session.cpp) are interoperability references. They are not a guarantee of Google certification or ID4 compatibility.
- QNX documents [USB client ownership](https://www.qnx.com/developers/docs/6.5.0SP1/ddk_en/usb/overview.html), [vendor transfers](https://www.qnx.com/developers/docs/6.5.0SP1/ddk_en/usb/usbd_setup_vendor.html), [bulk I/O](https://www.qnx.com/developers/docs/6.5.0SP1/ddk_en/usb/usbd_setup_bulk.html), [timeouts](https://www.qnx.com/developers/docs/6.5.0SP1/ddk_en/usb/usbd_io.html) and [completion status](https://www.qnx.com/developers/docs/6.5.0SP1/ddk_en/usb/usbd_urb_status.html).
- [A similar 2015 F32 compatibility report](https://github.com/JayJay3071/nbt-android-auto/issues/181) and [project porting notes](https://github.com/JayJay3071/nbt-android-auto/blob/main/CONTRIBUTING.md) explain why an original NBT installer cannot establish Evo ID4 support.
