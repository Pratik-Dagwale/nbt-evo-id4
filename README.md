# NBT Evo ID4 and wired Android Auto

> [!WARNING]
> **Use at your own risk. Keep ENET disconnected.**
> This is experimental software. There is **no working BMW head-unit installer or tested recovery procedure** for stock NBT Evo ID4 here. Never copy these files to a vehicle or run the original NBT installers on an Evo. Incompatible software can disable the display, reversing camera, audio or other functions and may require professional repair. A successful PC or phone check cannot make a car safe to modify.

The goal is wired Android Auto on stock NBT Evo ID4 without an MMI box. The [native receiver](native/README.md) now handles an encrypted video-only session on an isolated test bench. A generated 30-frame 720p H.264 sequence travels through channel setup, reassembly, software decoding and an off-screen output callback. Tests compare every visible pixel with FFmpeg and interrupt the stream to check camera and warning priority. The QNX driver and vehicle events use test doubles. [See the test and its limits](native/bench.md#encrypted-video-test).

A successful version check on a phone establishes only the first protocol exchange. The encrypted tests use separate test identities. Real phone authentication, direct USB accessory operation on the head unit, BMW integration and end-to-end projection remain unverified.

## Live phone projection on Windows

[**EvoLive.exe**](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoLive.exe) · [Setup and test instructions](docs/live.md) · [SHA-256](dist/SHA256SUMS.txt)

EvoLive is a standalone Windows x64 launcher. It uses a USB data cable and the Android Auto developer server to show a real phone's Android Auto interface on a laptop. Install Google's **Android Auto Desktop Head Unit Emulator** and **Android SDK Platform-Tools** separately. The existing EvoBench installer remains unchanged. There is no need to repeat a successful EV1 test.

Google's desktop emulator acts as the receiver for this test. The candidate wide profile requests 1280 × 480 visible pixels and right-hand drive. Use **1** and **2** to try rotary navigation, then **Alt+Q** to exit. The EV2 line records your observations and cleanup status. Keep the BMW disconnected, use only a trusted computer, and stop on security warnings. These unsigned programs have no BMW installer.

## Windows tools 1.1

[**EvoBenchSetup.exe**](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoBenchSetup.exe) · [Checksums and installation instructions](dist/README.md) · [Phone guide](docs/phone-check.txt)

**Use at your own risk. Windows only. No BMW installation or rollback.** Leave ENET disconnected and keep Windows protections enabled.

| Tool | What it can do |
| --- | --- |
| EvoBench | Check a manually entered software label and local package without executing it. The result explains why head-unit installation is blocked. Export a report with fixed labels. |
| EvoPhoneCheck | Optionally request a protocol version from one phone running Google's Android Auto developer server. The utility ends the connection before authentication. No desktop emulator is used for this check. |
| EvoBenchSetup | Install both tools, the warning and the phone guide for the current Windows user. Remove them using Windows Settings → Apps → Installed apps. All changes made by Setup stay on the PC. |

The Windows builds are unsigned. [Read the warning](setup/WARNING.txt) before running them. The [owner guide](docs/owner-testing.md) explains what still blocks any vehicle test.

The [optional phone test](docs/phone-check.txt) requires Google's Android SDK Platform-Tools, Android Auto developer mode and USB debugging on a trusted personal computer. Skip it if unsure. Never share a phone screenshot or diagnostic dump. Only the single EV1 line is needed. The test does not assess the car's USB accessory path.

## EvoBench desktop utility

**Windows 11 x64 • USB phone test • compatibility checks • no vehicle writes**

EvoBench helps identify a BMW head unit, checks a file header and runs an Android Auto test on a laptop through Google's Desktop Head Unit (DHU). It does **not** install Android Auto on a BMW, flash ID4 to ID6, unlock a head unit or connect over ENET. The BMW display remains unchanged.

## Get started

1. Verify the [Windows download](dist/README.md) first. Use **EvoBenchSetup.exe** to install for your Windows account, or choose the standalone **EvoBench.exe**. If Windows blocks the program, stop.
2. Start as a normal user. The pre-filled **NBTevo_D15252I** is an example from a BMW service bulletin. Enter the software line or map name from **Navigation → Options → Navigation system version**. The result updates as you type. The program never reads the car.
3. Use **Inspect file** to identify a 32-bit x86 or ARM ELF file, Windows PE file or ZIP archive. The program reads a 4 KiB header and checks the full SHA-256 if the file size matches one of four known packages. A match identifies the original NBT package even if renamed. An unknown file is never approved. No inspected package is launched.
4. **USB test** is optional. It requires Google's separately installed emulator and an Android phone. **ID4 options** explains the two routes for stock ID4.
5. **Save report** creates a UTF-16 text file with fixed labels. It excludes raw input, filenames and USB identifiers. Pick a new filename each time.

## Other options and their limits

| Goal | Practical route for a stock NBT Evo ID4 |
| --- | --- |
| Android Auto on the BMW display | Confirm a separate **NBT Evo ID4-compatible receiver** with the supplier. Check display type, audio routing, microphone, controller and camera retention. Use its designated data USB port or supported wireless connection. |
| Wireless projection | The receiver must support Android Auto. Bluetooth pairs the phone and Wi-Fi carries projection. A USB wireless adapter alone presupposes an existing wired receiver. |
| Some Android features without changing firmware | Check **ConnectedDrive → Connection Assistant** and BMW Apps availability. Try My BMW and AAIdrive with the phone plugged directly into the car via USB. Select Bluetooth Audio for music if supported. This can add music controls and notifications. It does not produce the Android Auto screen. |
| USB Android Auto on a laptop | Use the DHU procedure below. Success verifies only this desktop session. |

Complete setup while parked. The QR codes lead to the [My BMW international Play Store listing](https://play.google.com/store/apps/details?id=de.bmw.connected.mobile20.row) and [BimmerGestalt AAIdrive](https://play.google.com/store/apps/details?id=me.hufman.androidautoidrive). Availability varies by market, phone, software and BMW service entitlement. See [AAIdrive requirements](https://github.com/BimmerGestalt/AAIdrive#install) and [connection tips](https://bimmergestalt.github.io/AAIdrive/connection.html).

## Alternative USB accessory test in EvoBench

Use [EvoLive](docs/live.md) if USB debugging is already set up. The older EvoBench test below uses direct USB accessory mode. Keep the two tests separate.

1. Follow [Google's DHU setup guide](https://developer.android.com/training/cars/testing/dhu) for the test phone, including Android Auto developer mode, and update Android Auto. In Android Studio open **SDK Manager → SDK Tools** and install **Android Auto Desktop Head Unit Emulator** 2.x. Leave its USB libraries in place.
2. Connect only the intended unlocked phone to the **PC** with a data cable. No vehicle cable is needed. Choose **USB test → Refresh USB**. A Google USB vendor ID is only a hint. Many phones become identifiable only after the DHU starts accessory mode. Windows may require WinUSB. Consult Google's documentation if the connection fails.
3. If the standard SDK path was not found, use **Locate SDK tool** to select your trusted local SDK file under `extras\google\auto\desktop-head-unit.exe`. The path is checked, but the executable is not digitally authenticated by EvoBench. Confirm the displayed path before starting. Do not select an untrusted SDK copy.
4. Select **Start rotary test** or **Start touch test**. EvoBench starts the chosen application directly with `--usb` and either `--input=rotary` or `--input=touch`. Respond to any prompts on the phone. Verify the Android Auto screen in the emulator. A running process or detected accessory is insufficient evidence of projection.
5. In rotary mode, **1 / 2** turn the dial, arrows move, **Enter** selects and **Backspace** goes back. In touch mode use the mouse. Close the DHU separately to stop the test. Closing EvoBench leaves the emulator running.

### Offline release identification

The four SHA-256 values and file sizes in [releases.h](src/releases.h) come from GitHub release metadata for the Windows installer and Python ZIP in [JayJay3071 v2026.12.14](https://api.github.com/repos/JayJay3071/nbt-android-auto/releases/tags/v2026.12.14) and [valinet v2026.12.14.48-be19f03d](https://api.github.com/repos/valinet/nbt-aacp/releases/tags/v2026.12.14.48-be19f03d). All four target original NBT. The list is a fixed snapshot. No packages are downloaded, executed or unpacked during inspection. Even a genuine copy is incompatible with NBT Evo.

## Evidence

Reviewed 19 December 2026. No verified software-only receiver for stock **NBTevo_D15252I** was established.

- [BMW SI B65 25 15, page 3](https://static.nhtsa.gov/odi/tsbs/2016/MC-10151027-9999.pdf#page=3) shows this exact identifier alongside EVO maps. [BMW head unit guide, pages 9 and 11](https://static.nhtsa.gov/odi/tsbs/2018/MC-10152674-9999.pdf) distinguishes original NBT from NBT Evo. The menu or model year alone is inconclusive. Regional examples do not establish a specific car's equipment.
- [valinet/nbt-aacp](https://github.com/valinet/nbt-aacp#install) and [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto#install) target original NBT on QNX 6.5 x86, with NEXT maps and HU_NBT. Both exclude Evo. [JayJay's 14 December prerelease](https://github.com/JayJay3071/nbt-android-auto/releases/tag/v2026.12.14) distinguishes the tested features from the untested Android Auto and wireless paths.
- [The porting notes](https://github.com/JayJay3071/nbt-android-auto/blob/main/CONTRIBUTING.md) identify a different vehicle integration library. [Issue 178](https://github.com/JayJay3071/nbt-android-auto/issues/178) discusses the hardware and software gap. The maintainer also confirmed that an [early 2015 F32 with stock Evo ID4](https://github.com/JayJay3071/nbt-android-auto/issues/181) is unsupported. Changing a Windows installer's check cannot supply a compatible receiver, video decoding, audio routing or control integration.
- [NBTFoundry](https://github.com/NBTFoundry) targets iDrive 6. The separate [NBT-AAD compatibility table](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/blob/main/requirements.md) lists a converted ID4 unit running ID6. That result cannot establish support on original ID4 firmware.
- [BMW Australia, page 46](https://www.bmw.com/content/dam/bmw/marketAU/bmw_com/pdf/BMW_CD_TC_AU-EN_2025.03_Final.pdf.asset.1748330566121.pdf#page=46) describes the factory OS 7 or later requirement. [Google requirements](https://support.google.com/androidauto/answer/6348019) and [pairing](https://support.google.com/androidauto/answer/6348029) explain wired and wireless operation. [BimmerTech](https://www.bimmer-tech.net/products-android-auto-mmi-pro-retrofit) lists F-series Evo ID4 support for an external interface, subject to individual vehicle checks.

## Build and verify

On Windows with x64 MinGW-w64 GCC and GNU ar on PATH, run `build.cmd`. This runs the C tests and creates `build\EvoBench.exe`, `build\EvoPhoneCheck.exe` and `build\EvoLive.exe` plus a separate Windows static library in `native\build\libevocore.a`. The optional phone test uses a local ADB service. To build the current-user setup executable with Inno Setup 6.3 or later installed, run `setup\build.cmd`. See [verification and build notes](docs/testing.md) for the portable build and test coverage. [Windows CI](https://github.com/Pratik-Dagwale/nbt-evo-id4/actions) builds against Windows headers, tests the GUI and saves a separate native artifact.

Independent project. BMW and Google do not endorse this utility. No BMW firmware, Google emulator, third-party head-unit software or access credentials are included.
