# Live Android Auto on a Windows 11 laptop

> [!WARNING]
> **Use at your own risk. Keep the BMW and ENET disconnected.** This optional test uses a real phone. USB debugging gives a trusted computer extensive access to it. Only use a private computer you control. Never disable Windows security or change USB drivers for this test. Skip it if unsure.

## What this checks

The phone runs Android Auto. Google's [Desktop Head Unit emulator (DHU)](https://developer.android.com/training/cars/testing/dhu) acts as the receiver and displays the phone's live interface on Windows. EvoLive starts that session, configures its screen and asks what you saw. Google handles the phone protocol. The experimental native receiver runs separately in development tests.

A successful EV1 version reply is enough to move on from the version check. You can skip rerunning it. EV2 checks for a visible interface and navigation using keyboard shortcuts for a rotary controller. It cannot validate BMW USB accessory mode, the physical screen, iDrive, audio, Bluetooth, camera priority or installation.

## Prepare once

1. In Android Studio, open **SDK Manager → SDK Tools**. Install Google's **Android Auto Desktop Head Unit Emulator** 2.x and **Android SDK Platform-Tools**. Keep the other SDK files in place. EvoLive expects the standard local folder under `%LOCALAPPDATA%\Android\Sdk`. Neither Google program ships with this project.
2. Use the standalone [**EvoLive.exe**](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoLive.exe) for x64 Windows. The existing EvoBench 1.1 installer is unchanged and does not contain it. Verify its entire SHA-256 against the [published manifest](../dist/SHA256SUMS.txt) before running. Use PowerShell in the download folder.

   ```powershell
   Get-FileHash .\EvoLive.exe -Algorithm SHA256
   ```

   The executable is unsigned. Stop if the file is missing from the manifest, the hash differs or Windows blocks it. A matching hash checks file integrity only.
3. Close other phone tools and desktop receivers. Keep the phone unlocked. Temporarily enable USB debugging on the phone, connect it to your trusted computer with a USB data cable and approve only that computer’s prompt. Follow [Google's ADB guide](https://developer.android.com/tools/adb#Enabling) if needed. Use the same Android Auto developer settings as for EV1. In Android Auto settings open **⋮ → Start head unit server**. For a first connection, Google may require **Previously connected cars → Add new cars to Android Auto**.

## Run once

1. Open **EvoLive.exe** as a normal user. Type **LIVE** and press Enter. A blank response cancels. Keep this console open until cleanup finishes. Do not run EvoBench's separate USB test or manually create a forward.
2. If Android Auto requests setup on the phone, review the prompts. Only agree to permissions you accept. Keep the screen private. Messages, your location or media may appear.
3. Look for the Android Auto dashboard or app launcher in Google's window. A blank window or loading logo is insufficient. With that window focused, press **1** and **2** to move the highlight. **Enter** selects and **Backspace** returns. No destination, message or call is needed.
4. Press **Alt+Q** in the DHU window to exit. The launcher allows up to ten minutes. It then attempts to remove the port forward and temporary display profile. Stop the phone's **head unit server**, unplug USB and turn off USB debugging if enabled for this test.
5. Answer the two observation prompts with **y**, **n** or Enter for unknown. Share only the single line starting with **EV2**. Keep all logs, screenshots, phone identifiers, credentials and vehicle details private.

## Interpret the result

| Field | Meaning and action |
| --- | --- |
| RUN=OK | Google's process exited successfully. VIEW and ROTARY reflect the owner's answers. An exit code alone proves no projection. |
| VIEW=NO or UNKNOWN | The owner did not confirm a visible dashboard or launcher. ROTARY is skipped. |
| RUN=MISSING | Check both Google SDK tools and the default local installation. |
| RUN=FORWARD | USB approval, the selected phone, ADB configuration or an occupied port prevented setup. Leave existing forwards alone. |
| RUN=PROFILE or START | The launcher could not prepare a private profile or start the local receiver. Keep security settings enabled. |
| RUN=FAILED, CANCEL or TIMEOUT | The receiver exited with an error, the session was interrupted or its time budget expired. |
| CLEANUP=OK | ADB reported removal and the launcher deleted its temporary profile. Phone settings still require manual cleanup. |
| CLEANUP=NA | The launcher did not confirm creation of a port forward. |
| CLEANUP=CHECK | Cleanup was uncertain. Stop the server, disconnect the phone, turn debugging off and restart the PC before any retry. Do the same if you force-closed the console or lost power. |

## Implementation and limits

The [launcher](../native/live/main.c) requests 1280 × 720 at 30 fps and 160 dpi, with 240 total vertical margin pixels cropped to a candidate 1280 × 480 viewport. It assumes right-hand drive for the desktop profile. A diagonal alone cannot confirm a panel's pixel size. This is a requested configuration, with no measured frame rate or physical calibration.

EvoLive uses [the same USB-only ADB helper](../native/phone/bridge.c) as EV1. It refuses ADB server overrides and requests a temporary no-rebind forward on TCP 5277. Leave other ADB tools closed until it finishes. ADB can leave its own local server running. The launcher starts the installed SDK executable directly in its own folder using `--adb=5277`, `--input=rotary` and a private temporary INI. It does not modify the SDK defaults, sign or authenticate the SDK files, record video, read DHU logs, make a packet capture or send results. The separate Google tools and phone follow their own settings.

Build from the repository root with x64 MinGW-w64 GCC using `native\live\build.cmd`. Use `native\live\build.cmd test` with Python 3 for the isolated Windows process checks. Only test builds can use substitute executables. A passing test run still requires manual visual confirmation on a physical phone.
