@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0..\.." || exit /b 1
call "%~dp0setup_dev.cmd" || goto failed
rem 使用导出时已验证过的 Python，无需单独配置 PATH。
set "python_exe="
for /f "usebackq tokens=1,* delims==" %%K in ("build\godot\CMakeCache.txt") do (
    if "%%K"=="_Python3_EXECUTABLE:INTERNAL" set "python_exe=%%L"
)
if not exist "%python_exe%" (
    echo 缺少 Python，请手动运行 cmake -S . -B build/godot -DPython3_EXECUTABLE=完整路径/python.exe 1>&2
    goto failed
)
"%python_exe%" -X utf8 -B scripts\launch_nautilus.py || goto failed
exit /b 0
:failed
echo 启动失败，请检查上方输出与 scripts/local-dependencies.md。 1>&2
pause
exit /b 1
