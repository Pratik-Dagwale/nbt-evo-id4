@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist build mkdir build
set "FLAGS=-std=c99 -Wall -Wextra -pedantic -Werror -O2"
for %%M in (aoa wired presentation viewport discovery video output) do (
  gcc.exe %FLAGS% -c %%M.c -o build\%%M.o || goto failed
)
if exist build\libevocore.a del /q build\libevocore.a
ar.exe rcs build\libevocore.a build\aoa.o build\wired.o build\presentation.o build\viewport.o build\discovery.o build\video.o build\output.o || goto failed
for %%M in (aoa wired presentation viewport discovery video output) do (
  gcc.exe %FLAGS% tests\%%M_test.c build\libevocore.a -o build\%%M_test.exe || goto failed
  build\%%M_test.exe || goto failed
)
echo Windows core library and seven test suites passed. No car or phone connection.
popd
exit /b 0
:failed
popd
exit /b 1
