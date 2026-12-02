@echo off
setlocal
set "dist=%~dp0..\build\godot-win\dist"
for %%F in (Nautilus.exe Nautilus.pck nautilus_api.dll nautilus_godot.dll data\world.yaml) do (
    if not exist "%dist%\%%F" (
        echo Missing Godot export file: %%F 1>&2
        echo From the repository root, run: cmake --build build/godot-win --target nautilus_windows 1>&2
        exit /b 1
    )
)
copy /Y "%~dp0..\games\nautilus\templates\character\player.yaml" "%dist%\data\templates\character\player.yaml" >nul
if errorlevel 1 (
    echo Failed to copy player.yaml to the Godot export. 1>&2
    exit /b 1
)
set "bindings=%APPDATA%\Godot\app_userdata\Nautilus - Godot\input_bindings.yaml"
if exist "%bindings%" (
    del /q "%bindings%"
    if exist "%bindings%" (
        echo Failed to reset Nautilus key bindings. 1>&2
        exit /b 1
    )
)
start "" /D "%dist%" "%dist%\Nautilus.exe"
exit /b %errorlevel%
