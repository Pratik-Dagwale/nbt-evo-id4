@echo off
setlocal
cd /d "%~dp0"
where gcc.exe >nul 2>nul || (
  echo Install 64-bit MinGW-w64 GCC and add its bin folder to PATH.
  exit /b 1
)
if not exist build mkdir build
call native\check.cmd || exit /b 1
for %%T in (evidence bench releases) do (
  gcc.exe -std=c11 -Os -Wall -Wextra -Werror tests\%%T.c -o build\%%T.exe -lbcrypt || exit /b 1
  build\%%T.exe || exit /b 1
)
gcc.exe -std=c11 -Os -Wall -Wextra -Werror -municode -mwindows src\main.c -o build\EvoBench.exe -lbcrypt -lgdi32 -lcomdlg32 -lcfgmgr32 -lshell32 -luser32 -lkernel32 || exit /b 1
call native\phone\build.cmd || exit /b 1
call native\live\build.cmd || exit /b 1
echo Built EvoBench.exe, EvoPhoneCheck.exe and EvoLive.exe under build.
