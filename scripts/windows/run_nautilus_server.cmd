@echo off
chcp 65001 >nul
setlocal
set "NAUTILUS_DEV="
cd /d "%~dp0..\.." || exit /b 1
set "GAMEKIT_PROJECT_ROOT=%CD%"
rem 启动前准备同版的游戏包、共享地图和动画。
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare_nautilus.ps1" || exit /b 1
echo 正在启动服务端，请保持此窗口打开。
"build\godot\dist\Nautilus.exe" --headless --max-fps 100 -- --server
exit /b %errorlevel%
