@echo off
setlocal
pushd "%~dp0.." || exit /b 1
wsl.exe -d Ubuntu-24.04 -- bash scripts/build.sh web
if errorlevel 1 goto failed
wsl.exe -d Ubuntu-24.04 -- python3 scripts/open_web.py
if errorlevel 1 goto failed
popd
exit /b 0

:failed
set "result=%errorlevel%"
popd
echo Nautilus failed to start (exit code %result%). 1>&2
pause
exit /b %result%
