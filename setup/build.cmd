@echo off
setlocal
pushd "%~dp0.." || exit /b 1
call build.cmd || goto failed
copy /Y build\EvoPhoneCheck.exe EvoPhoneCheck.exe >nul || goto failed
copy /Y build\EvoBench.exe EvoBench.exe >nul || goto failed
powershell.exe -NoProfile -File ".\setup\build.ps1" || goto failed
popd
exit /b 0
:failed
popd
exit /b 1
