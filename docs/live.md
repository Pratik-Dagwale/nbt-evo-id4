# Live Android Auto on a Windows 11 laptop

> [!WARNING]
> **Use at your own risk. Keep the BMW and ENET disconnected.** This optional test uses a real phone. USB debugging gives a trusted computer extensive access to it. Only use a private computer you control. Never disable Windows security or change USB drivers for this test. Skip it if unsure.

## If the receiver closed by itself

Choose **BASIC** in **EvoLive 1.1**. If you see only the old LIVE prompt, press Enter to cancel and get the updated file below. Leave the other Windows tools installed. There is no need to repeat a successful EV1 version check.

A result of `EV2 RUN=OK VIEW=NO` means the desktop receiver returned zero and you saw no Android Auto dashboard. It leaves the cause open. BASIC launches Google's [Desktop Head Unit (DHU)](https://developer.android.com/training/cars/testing/dhu) with no arguments in the same console. Google’s startup messages can remain visible there after its window disappears. Keep those messages private.

The phone supplies the live Android Auto interface. Google’s emulator handles the receiver protocol on the PC. This test cannot establish compatibility with the custom native receiver or the BMW’s USB port, display, iDrive, Bluetooth or camera.

## Prepare once

1. In Android Studio, open **SDK Manager → SDK Tools**. Install Google's **Android Auto Desktop Head Unit Emulator** 2.x and **Android SDK Platform-Tools**. Keep the other SDK files in place. EvoLive expects the standard local folder under `%LOCALAPPDATA%\Android\Sdk`. Neither Google program ships with this project.
2. Use the standalone [**EvoLive.exe**](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoLive.exe) for x64 Windows. The existing EvoBench 1.1 installer is unchanged and does not contain it. Verify its entire SHA-256 against the [published manifest](../dist/SHA256SUMS.txt) before running. Use PowerShell in the download folder.

   ```powershell
   Get-FileHash .\EvoLive.exe -Algorithm SHA256
   ```

   The executable is unsigned. Stop if the file is missing from the manifest, the hash differs or Windows blocks it. A matching hash checks file integrity only.

## Run BASIC once

1. Close other phone tools and desktop receivers. On the phone, check **Android Auto → Previously connected cars → Add new cars to Android Auto**. It should be on for first use. Note its original setting if you change it.
2. In Android Auto settings, stop the **head unit server** if it is still running, then select **⋮ → Start head unit server**. Check for the running notification. Unlock the phone, enable USB debugging temporarily and connect only this phone to your trusted laptop with a USB data cable. Approve only your own computer. See [Google’s ADB guide](https://developer.android.com/tools/adb#Enabling).
3. Open **EvoLive.exe** as a normal user. Type **BASIC** and press Enter. Keep the console open and watch the unlocked phone for setup or permission requests. Review them before accepting. The receiver may display private content and play audio.
4. Look for a dashboard or app list on the **laptop**. A loading logo or a blank window is insufficient. If the receiver stays open, press **Alt+Q** in its window to exit after checking. If it closes on its own, wait for the questions in EvoLive. Keep the main console open until cleanup finishes.
5. Stop the phone's head unit server, unplug USB and turn debugging off if enabled for this test. Restore any temporary settings.
6. Enter **y** or **n** for each observation, or press Enter if unsure. If the window closed by itself before showing Android Auto, answer **n** to both questions. If asked for a clue, pick a single digit from the menu or press Enter. Do not paste messages. Share only the single line starting with **EV3**.

### Read the EV3 line

| Field | Meaning |
| --- | --- |
| RUN=ZERO or NONZERO | The receiver's exit code. Zero alone cannot prove projection. |
| TIME | Approximate process duration, including startup and phone prompts. UNDER5S, 5TO29S and 30SPLUS are time ranges. NA means the receiver never started. |
| VIEW | Your observation of the dashboard or app list. |
| END | USER or AUTO reflects whether you closed it. STOPPED indicates a launcher interruption, wait error or time limit. |
| HINT | Your chosen clue. EvoLive never reads or parses the DHU output. NONE means you saw no error, UNKNOWN means you skipped the choice and NA means no clue was requested. |
| CLEANUP | OK means ADB reported removing the forward and local cleanup succeeded. NA means no forward was confirmed. For CHECK follow the recovery steps below. |

If BASIC shows a usable dashboard, the phone-to-desktop route worked for that session. A difference from LIVE could reflect receiver settings, console handling, phone setup or timing. If BASIC also closes immediately, the time range and the clue help narrow the next investigation. Avoid guessing a cause or changing drivers.

## Other results and cleanup

- **MISSING** means a local SDK program was unavailable. Check the default installation and leave the bundled USB library alongside the receiver.
- **CONSOLE** means BASIC could not use a Windows console. Open the executable directly in your own Windows session.
- **FORWARD** can indicate an unapproved connection, multiple devices, a conflicting forward or an ADB override. Leave any existing forward alone. Do not run the other USB tests concurrently.
- **PROFILE** or **START** means the launcher could not prepare the wide profile or start the receiver. Keep security protections enabled.
- **FAILED**, **CANCEL** or **TIMEOUT** indicates an error, interruption or the ten-minute limit.
- For **CLEANUP=CHECK**, an unexpected shutdown or power loss, stop the server, disconnect USB, turn debugging off and restart the PC before any retry.

## Optional LIVE mode

The original **LIVE** option still uses the wide desktop profile and a separate console. In the DHU display use **1** and **2** to move focus, **Enter** to select and **Backspace** to go back. **Alt+Q** exits. Return to EvoLive and report the EV2 line. A rotary check is skipped unless you confirm the dashboard appeared. Apply the same phone and USB cleanup each time.

## Implementation and limits

Both modes use the [USB-only ADB helper](../native/phone/bridge.c). It requests one no-rebind forward on TCP 5277, refuses ADB overrides and attempts removal after a confirmed registration. ADB can leave its own local server running. No additional test socket is opened. No SDK files are changed. The launcher does not record the display, collect diagnostics, send results or verify SDK signatures.

- **BASIC** follows Google's no-argument startup in the SDK's own directory. Google can still read an existing `~/.android/headunit.ini`. EvoLive leaves that file alone. The receiver and launcher share a console so its output can stay visible. A receiver that produces no text can still close silently.
- **LIVE** adds `--adb=5277`, `--input=rotary` and a temporary profile. It requests 1280 × 720 at 30 fps, 160 dpi, right-hand drive and 240 total vertical margin pixels cropped to 1280 × 480. These are test assumptions. A diagonal alone cannot confirm the screen's pixel dimensions.

Build from the repository root with x64 MinGW-w64 GCC using `native\live\build.cmd`. Use `native\live\build.cmd test` with Python 3 for the isolated Windows process checks. Only test builds can use substitute executables. A passing test run still requires manual visual confirmation on a physical phone.
