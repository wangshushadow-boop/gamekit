@echo off
chcp 65001 >nul
setlocal
set "NAUTILUS_DEV="
cd /d "%~dp0..\.." || exit /b 1
set "GAMEKIT_PROJECT_ROOT=%CD%"
rem 源码更新后先导出；多开客户端时复用同一份最新游戏包。
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare_nautilus.ps1" || exit /b 1
rem 自动寻找同一局域网的世界并加入。
"build\godot\dist\Nautilus.exe" -- --client
exit /b %errorlevel%
