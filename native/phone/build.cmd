@echo off
setlocal
pushd "%~dp0..\.." || exit /b 1
if not exist build mkdir build
set "FLAGS=-std=c99 -Wall -Wextra -Werror -pedantic -Os -s"
set "SRC=native\phone\main.c native\phone\bridge.c native\phone\session.c native\wired.c native\aoa.c"
set "LIBS=-lws2_32 -lshell32 -lole32 -luuid"
gcc.exe %FLAGS% %SRC% -o build\EvoPhoneCheck.exe %LIBS% || goto failed
if /i "%~1"=="test" (
  gcc.exe %FLAGS% -DEV_PHONE_TEST_BRIDGE %SRC% -o build\phone_fixture.exe %LIBS% || goto failed
  gcc.exe %FLAGS% native\phone\tests\fake_adb.c -o build\fake_adb.exe || goto failed
  python.exe native\phone\tests\check.py build\phone_fixture.exe || goto failed
)
popd
exit /b 0
:failed
popd
exit /b 1
