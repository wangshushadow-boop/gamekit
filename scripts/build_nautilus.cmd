@echo off
chcp 65001 >nul
setlocal
set "build_dir=%~dp0..\build\godot-win"
set "dist=%build_dir%\dist"
if not exist "%build_dir%\CMakeCache.txt" (
    echo 请先按 engines/godot/nautilus/README.md 配置 build/godot-win。 1>&2
    exit /b 1
)
rem 使用配置工程时选定的编译器，双击也能找到工具。
set "cmake_exe=cmake"
set "cxx="
for /f "usebackq tokens=1,* delims==" %%K in ("%build_dir%\CMakeCache.txt") do (
    if "%%K"=="CMAKE_COMMAND:INTERNAL" set "cmake_exe=%%L"
    if "%%K"=="CMAKE_CXX_COMPILER:FILEPATH" set "cxx=%%L"
)
if defined cxx for %%C in ("%cxx:/=\%") do if /i "%%~nxC"=="cl.exe" (
    call "%%~dpC..\..\..\..\..\..\Auxiliary\Build\vcvars64.bat"
    if errorlevel 1 exit /b 1
)
rem 导出客户端、服务端共用的游戏数据和动画轨迹。
"%cmake_exe%" --build "%build_dir%" --target nautilus_local_windows
if errorlevel 1 exit /b 1
for %%F in (Nautilus.exe Nautilus.pck nautilus_api.dll nautilus_godot.dll data\config\world.yaml data\config\definitions\planets\types.yaml data\config\input.yaml data\client\input_defaults.yaml data\client\threejs\camera.yaml) do (
    if not exist "%dist%\%%F" (
        echo 缺少导出文件 %%F 1>&2
        exit /b 1
    )
)
exit /b 0
