# Windows 11 x64 downloads

> [!WARNING]
> **Use at your own risk. Keep ENET disconnected.**
> These are unsigned Windows programs. No BMW head unit is supported for installation. Never load these files onto an NBT or NBT Evo. Incompatible changes could disable the display, reversing camera or other functions and require professional recovery.

## EvoLive 1.1 standalone

[**EvoLive.exe**](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoLive.exe) starts a live Android Auto desktop test using an unlocked Android phone and Google's separately installed SDK tools over USB. For a receiver window that closed unexpectedly, follow the [BASIC instructions](../docs/live.md) and share only the EV3 line. Verify `Get-FileHash .\EvoLive.exe -Algorithm SHA256` against [SHA256SUMS.txt](SHA256SUMS.txt). Stop on a mismatch or a Windows security warning. The application runs without installation. Delete the executable to remove it.

This file came from the [Windows build and launcher tests](https://github.com/Pratik-Dagwale/nbt-evo-id4/actions/runs/50338374516) for [source a742767](https://github.com/Pratik-Dagwale/nbt-evo-id4/commit/a7427673ff7d546cd0d60af6273b908c8bcff155). Windows Server 2025 ran the launcher with substitute SDK tools and tested cancellation on the production executable. Real phone projection requires a separate owner test.

## EvoBench 1.1

[**EvoBenchSetup.exe**](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoBenchSetup.exe) installs both programs and their instructions only for your Windows account. The installer does not need a phone, a car, administrator rights or an Internet connection. Select **EvoBench – Local compatibility check** in the Start menu to inspect a label or package. Remove the tools through **Settings → Apps → Installed apps**.

The two programs are also available individually as [EvoBench.exe](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoBench.exe) and [EvoPhoneCheck.exe](https://github.com/Pratik-Dagwale/nbt-evo-id4/raw/main/dist/EvoPhoneCheck.exe). The latter is an optional developer tool. [Read the phone guide](../docs/phone-check.txt) before deciding whether to grant USB debugging access.

Check your download in PowerShell from its folder.

```powershell
Get-FileHash .\EvoBenchSetup.exe -Algorithm SHA256
```

Compare the entire result with [SHA256SUMS.txt](SHA256SUMS.txt). Stop on a mismatch or a Windows security warning. A checksum does not prove that a program is safe.

The original three files came from the [Windows build and installation test](https://github.com/Pratik-Dagwale/nbt-evo-id4/actions/runs/50292574133) for [source commit 3660964](https://github.com/Pratik-Dagwale/nbt-evo-id4/commit/36609646096aebcf436458d8302e5eeec1a562b4). The test machine ran Windows Server 2025. The [native checks](https://github.com/Pratik-Dagwale/nbt-evo-id4/actions/runs/50292574099) used fixtures and a test server. No car or physical phone was used.
