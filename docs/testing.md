# Verification notes

## Checks in this repository

| Check | Coverage |
| --- | --- |
| [Portable receiver core](../native/README.md) | USB setup, version handling, video discovery, channel state, display guard and geometry on Windows and Linux. The Linux job also exercises encrypted H.264 transport, FFmpeg decoding and the QNX test driver. |
| `tests/evidence.c` | 47 labels including the example EVO build, confusing I/1/L suffixes, mixed evidence, unsupported and missing labels. Synthetic ELF, ZIP and PE files, truncated headers and malformed offsets. 12,000 deterministic random binary and text pairs. |
| `tests/bench.c` | USB accessory, audio-only and other devices. Malformed device lists. SDK paths, quoting, buffer capacity, rotary and touch selection. All 2,160 combinations of recognised unit, file, USB and process status in the report generator. |
| `tests/releases.c` | All four release sizes, SHA-256 matching, same-size changes, Windows BCrypt streaming and a synthetic file with a known digest. |
| `tests/test_cross.py` | Five checks covering reproducibility, PE structure, missing symbols, invalid import paths and oversized stack frames on the cross build. |
| `tools/qr.py --check` | Regenerates both Google Play codes and decodes them using ZBar at two sizes. |
| `tests/window.ps1` | With the Windows workflow, check the three pages and USB refresh, then ask each process to close cleanly. |

## EvoLive on Windows

Run `native\live\build.cmd test` for a separate launcher build using substitute ADB and DHU executables. Windows tests check consent, refusals, missing tools, command arguments, the display profile, process errors, a hung child, owner observations and cleanup. BASIC tests verify that the child shares the console, receives no arguments and can run without a profile directory. They include an automatic close with exit code zero and no dashboard, nonzero exits, interrupted sessions, unknown answers and private text exclusion from the result. BASIC returns process code 2 for an unconfirmed or interrupted display after a zero receiver exit, and 1 on operational failure. A normal user-confirmed session returns 0. Cancelling at the initial prompt also returns 0 without starting a session. CI exercises only cancellation on the production launcher. The [live desktop test](live.md) requires a physical phone and Google's own SDK tools.

## Windows 1.1 setup and phone client

GitHub Actions builds with MinGW-w64 and packages with Inno Setup 6. The installer test uses a fresh temporary directory, verifies four installed files, current-user registration, Start menu shortcuts and uninstallation on Windows Server 2025. It cannot validate a physical Windows 11 machine.

The phone client test builds a separate executable with a fake bridge. An isolated Python server exercises 22 cases including cancellation, ambiguous forwarding settings, stale or refused setup, a silent peer, a split reply and failed cleanup. The production binary is run with cancellation only. No real phone or car is attached. The USB test in the EvoBench GUI uses Google's separate desktop emulator.

The [published builds](../dist/README.md) are from the Windows job. The optional Debian cross build below is a separate GUI-only build. Its output differs from the MinGW-w64 executable.

## Portable executable

The optional fallback build for EvoBench alone runs on x86-64 Debian 13 with GCC 14, LLVM 19, GNU binutils 2.44 and Python 3.12. The optional cross builder is specific to this application. It emits Win64 calling conventions with fixed stack frames, assembles COFF using LLVM, and links explicit Windows imports. The normal Windows build uses the Windows SDK headers supplied by MinGW-w64 instead of the small ABI declarations in `src/winlite.h`. The two build outputs will differ.

```sh
mkdir -p build
python3 tools/cross.py src/main.c tools/imports.txt build/EvoBench.exe
(cd dist && sha256sum -c SHA256SUMS.txt)
python3 tests/test_cross.py -v
python3 tools/qr.py --check
for suite in evidence bench releases; do
    gcc -std=c11 -fshort-wchar -Wall -Wextra -Werror -O1 -no-pie \
        -fsanitize=address,undefined -fno-omit-frame-pointer "tests/$suite.c" -o "/tmp/evobench-$suite"
    ASAN_OPTIONS=detect_leaks=0 "/tmp/evobench-$suite"
done
```

Only the QR generator needs ReportLab and libzbar. No Python installation is needed to run the Windows binary.

## Limits and manual acceptance checks

- Inspect **Head unit** with a valid label, then change it to an unknown one and confirm it updates. Try a ZIP and a PE file. A recognised format is not a compatibility or signature test.
- Run the desktop test on a physical Windows 11 PC with an unlocked Android phone, Google DHU 2.x and a data cable. Check rotary and touch operation separately, audio, disconnect, reconnection and clean shutdown. Record the exact phone, OS, DHU version and any WinUSB issues privately.
- Check reports for identifiers before sharing. Avoid uploading VINs, phone or vehicle serial numbers, raw logs, keys, firmware and third-party packages to this public repository.
- The test suite cannot establish live phone projection, BMW Apps eligibility or vehicle compatibility. There is no firmware rollback function because the program does not alter the vehicle.
