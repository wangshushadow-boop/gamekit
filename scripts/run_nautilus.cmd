@echo off
setlocal
set "build_dir=%~dp0..\build\godot-win"
set "dist=%build_dir%\dist"
if not exist "%build_dir%\CMakeCache.txt" (
    echo Configure build/godot-win first. See adapters/godot/nautilus/README.md. 1>&2
    exit /b 1
)
rem Reuse the tools selected at configure time, including when launched from Explorer.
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
"%cmake_exe%" --build "%build_dir%" --target nautilus_windows
if errorlevel 1 exit /b 1
for %%F in (Nautilus.exe Nautilus.pck nautilus_api.dll nautilus_godot.dll data\world.yaml) do (
    if not exist "%dist%\%%F" (
        echo Missing Godot export file: %%F 1>&2
        exit /b 1
    )
)
set "bindings=%APPDATA%\Godot\app_userdata\Nautilus - Godot\input_bindings.yaml"
if exist "%bindings%" (
    del /q "%bindings%"
    if exist "%bindings%" (
        echo Failed to reset Nautilus key bindings. 1>&2
        exit /b 1
    )
)
for %%R in ("%~dp0..") do set "GAMEKIT_PROJECT_ROOT=%%~fR"
start "" /D "%dist%" "%dist%\Nautilus.exe"
exit /b %errorlevel%
