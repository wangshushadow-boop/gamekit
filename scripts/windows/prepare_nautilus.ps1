# 两个启动入口共用同一个导出包，串行检查和构建，避免同时双击时覆盖文件。
param([switch]$Development)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$build = Join-Path $root 'build/godot'
$dist = Join-Path $build 'dist'
$lock = [System.Threading.Mutex]::new($false, 'Local\GameKit.Nautilus.WindowsExport')
try {
    try { [void]$lock.WaitOne() } catch [System.Threading.AbandonedMutexException] {}
    if ($Development) {
        # 避免每次启动都跨 WSL 重新配置两个构建树。新增、删除和修改源码均使清单失效。
        $manifest = Join-Path $root 'build/server/windows-dev.inputs'
        $inputs = 'CMakeLists.txt','CMakePresets.json','cmake','common','modules','games/nautilus','scripts/linux/setup_dev.sh'
        $signature = ($inputs | ForEach-Object { Get-ChildItem -LiteralPath (Join-Path $root $_) -Recurse -File } |
            Where-Object { $_.Extension -ne '.md' } |
            ForEach-Object { "$($_.FullName) $($_.Length) $($_.LastWriteTimeUtc.Ticks)" }) -join "`n"
        $required = 'server/games/nautilus/nautilus_server','native/games/nautilus/nautilus_world_tool',
                    'native/games/nautilus/nautilus_config_check','server/CMakeCache.txt','native/CMakeCache.txt'
        $absent = $required | Where-Object { -not (Test-Path -LiteralPath (Join-Path $root "build/$_")) }
        if ($absent -or -not (Test-Path -LiteralPath $manifest) -or [IO.File]::ReadAllText($manifest) -cne $signature) {
            & wsl.exe --cd $root --exec bash scripts/linux/setup_dev.sh --server
            if ($LASTEXITCODE) { exit $LASTEXITCODE }
            [IO.File]::WriteAllText($manifest, $signature)
        }
    }
    $pack = Get-Item (Join-Path $dist 'Nautilus.pck') -ErrorAction SilentlyContinue
    $missing = 'dist/Nautilus.exe','dist/nautilus_api.dll','dist/nautilus_godot.dll','dist/data/config/world.yaml',
               'dist/libwebrtc_native.windows.template_release.x86_64.dll','dist/data/config/input.yaml',
               'dist/data/client/threejs/camera.yaml','dist/data/client/input_defaults.yaml','lan-poses.txt' |
        Where-Object { -not (Test-Path -LiteralPath (Join-Path $build $_)) }
    if ($pack -and -not $missing) {
        $sources = 'CMakeLists.txt','cmake','common','modules','assets','engines/godot/common','engines/godot/nautilus',
                   'games/nautilus','engines/threejs/nautilus/config/camera.yaml','scripts/prepare_assets.py','scripts/merge_animations.py','scripts/retarget_animations.py'
        $newer = $sources | ForEach-Object { Get-ChildItem -LiteralPath (Join-Path $root $_) -Recurse -File } |
            Where-Object { $_.Extension -ne '.md' -and $_.LastWriteTimeUtc -gt $pack.LastWriteTimeUtc } | Select-Object -First 1
        if (-not $newer) { exit 0 }
    }
    $exe = Join-Path $dist 'Nautilus.exe'
    if (Get-Process -Name Nautilus -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) {
        throw '游戏包需要更新，请关闭本机正在运行的 Nautilus 服务端和客户端，再重新启动。'
    }
    & (Join-Path $PSScriptRoot 'build_nautilus.cmd')
    exit $LASTEXITCODE
} finally {
    $lock.ReleaseMutex()
    $lock.Dispose()
}
