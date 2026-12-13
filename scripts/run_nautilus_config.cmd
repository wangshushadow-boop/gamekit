@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0.." || exit /b 1
echo 正在打开螺屿配置工具。浏览器未打开时，请复制下方本机地址。关闭此窗口会停止配置服务。
wsl.exe -e python3 -B tools/config-editor/server.py --local --write-project --open-browser
if errorlevel 1 (
    echo 启动失败，请查看 tools/config-editor/README.md 中的环境准备说明。
    pause
    exit /b 1
)
