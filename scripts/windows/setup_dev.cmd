@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0..\.." || exit /b 1
where wsl.exe >nul 2>&1 || (
    echo 缺少 WSL，请手动执行 wsl --install -d Ubuntu，然后按 scripts/local-dependencies.md 准备本地 SDK。 1>&2
    exit /b 1
)
if not exist build\godot\CMakeCache.txt (
    echo 请在 x64 开发者命令提示符中按 engines/godot/nautilus/README.md 准备本地缓存后手动执行以下命令。 1>&2
    echo cmake -S . -B build/godot -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DZLIB_USE_STATIC_LIBS=ON -DGAMEKIT_BUILD_GODOT=ON "-DCMAKE_PREFIX_PATH=%CD%/build/deps/yaml-install;%CD%/build/deps/windows/sdk" "-DGAMEKIT_GODOT_CPP_DIR=%CD%/build/deps/godot-cpp-10" "-DGAMEKIT_GODOT_EXECUTABLE=%GODOT%" 1>&2
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare_nautilus.ps1" -Development
exit /b %errorlevel%
