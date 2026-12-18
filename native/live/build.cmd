@echo off
setlocal
pushd "%~dp0..\.." || exit /b 1
if not exist build mkdir build
set "FLAGS=-std=c99 -Wall -Wextra -Werror -pedantic -Os -s"
set "SRC=native\live\main.c native\phone\bridge.c"
set "LIBS=-lshell32 -lole32 -luuid -luser32"
gcc.exe %FLAGS% %SRC% -o build\EvoLive.exe %LIBS% || goto failed
if /i "%~1"=="test" (
  gcc.exe %FLAGS% -DEV_PHONE_TEST_BRIDGE -DEV_LIVE_TEST %SRC% -o build\live_fixture.exe %LIBS% || goto failed
  gcc.exe %FLAGS% native\phone\tests\fake_adb.c -o build\fake_adb.exe || goto failed
  gcc.exe %FLAGS% native\live\tests\fake_dhu.c -o build\fake_dhu.exe || goto failed
  python.exe native\live\tests\check.py build\live_fixture.exe || goto failed
)
popd
exit /b 0
:failed
popd
exit /b 1
