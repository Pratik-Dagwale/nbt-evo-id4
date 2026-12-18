# Owner testing for stock NBT Evo ID4

**Use at your own risk. No in-car test is ready. Keep ENET disconnected.** The receiver is development source. The existing EvoBench executable is a separate PC utility. There is no installer, no approved car-side test and no tested recovery image. An ENET cable alone cannot guarantee recovery.

## What helps now

Send only details you already know or can check on your disconnected phone.

- Phone make and model, Android version and Android Auto app version. Android Auto is usually listed under **Settings → Apps → Android Auto**. The version appears in App info or Android Auto settings, depending on the phone.
- Whether Android Auto has already worked over a USB data cable in a different compatible vehicle. No new test is required.
- If already known, the factory screen size, original USB port used for music and whether the car has a factory microphone and reverse camera. No disassembly or new photos are necessary.
- A navigation software label from the normal menu can identify the family. It does not establish the exact board revision or software interfaces. USB music playback confirms some data functionality only.

Keep VINs, serial numbers, account details, diagnostic logs, firmware and activation information out of public issues. Never share passwords or one-time codes. The compatibility check requires no coding software, root access, USB debugging, adapter changes or vehicle connection.

## Optional phone-only test

The separate [EvoPhoneCheck instructions](phone-check.txt) explain how to ask a real Android Auto developer server for its protocol version. This is optional. It requires temporary USB debugging on a trusted laptop, which grants powerful access to the phone. Skip this if you have any doubts. The only useful result is the EV1 line. The test does not use the BMW or prove projection.

### After a successful reply

A plain protocol 1.7 reply with status zero and no extension is accepted by the receiver. A successful cleanup means the forwarding command reported removal. It does not change the phone settings. Stop the phone server, disconnect USB and restore debugging settings. There is no need to repeat EV1. For a [live desktop test](live.md), start with BASIC, especially if the receiver previously closed on its own. Share only the EV3 result line. Keep all console output private. The [encrypted video test](../native/bench.md#encrypted-video-test) uses separate temporary identities. It cannot authenticate a real phone or authorise a vehicle installation.

## Factory display and calls

The [display tests](../native/bench.md) feed synthetic state changes to the receiver library. They cannot verify what a real camera or warning will do. Keep the factory Bluetooth pairing unchanged. Even when a USB port plays music, its ability to hand a phone to a projection receiver remains unproven.

## Before any vehicle test

1. An integrator needs an authorised development environment, compatible QNX toolchain and supported access to the relevant USB, display, audio and iDrive interfaces.
2. Use an independent, recoverable bench with matching ID4 hardware and software. Validate the recovery procedure and factory behaviour before exercising any receiver code. BMW [SI B65 13 16](https://static.nhtsa.gov/odi/tsbs/2016/MC-10146964-9999.pdf) warns that moving an Evo unit between vehicles can trigger component protection. Do not swap the car's unit as an experiment.
3. Confirm Android USB negotiation on a test phone and handle disconnects, power cycles, refusal and timeouts. Verify that normal BMW USB functions still work after every stop.
4. Only after a supported secure session exists, verify actual navigation video on the factory display, controller input, media, microphone, voice and call routing, audio focus, camera and warning priority, sleep and wake, and reliable return to the factory UI.
5. A specialist should document a reproducible recovery on matching hardware before considering any vehicle trial. The owner should never be responsible for rescuing a failed experiment.

If these conditions cannot be established, keep the vehicle unchanged. Passing code tests does not remove the hardware risk.
