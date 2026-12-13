@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0..\.." || exit /b 1
if not exist "build\godot\dist\Nautilus.exe" (
    echo 请先运行 run_nautilus_dev.cmd 并以第一个角色登录。 1>&2
    exit /b 1
)
echo 请在副窗口输入另一个角色名，只加入本机调试世界。
"build\godot\dist\Nautilus.exe" -- --client --dev-guest
exit /b %errorlevel%
