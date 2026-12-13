# 两个启动入口共用同一个导出包，串行检查和构建，避免同时双击时覆盖文件。
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$build = Join-Path $root 'build/godot-win'
$dist = Join-Path $build 'dist'
$lock = [System.Threading.Mutex]::new($false, 'Local\GameKit.Nautilus.WindowsExport')
try {
    try { [void]$lock.WaitOne() } catch [System.Threading.AbandonedMutexException] {}
    $pack = Get-Item (Join-Path $dist 'Nautilus.pck') -ErrorAction SilentlyContinue
    $missing = 'dist/Nautilus.exe','dist/nautilus_api.dll','dist/nautilus_godot.dll','dist/data/config/world.yaml',
               'dist/data/config/input.yaml','dist/data/client/threejs/camera.yaml','dist/data/client/input_defaults.yaml','lan-poses.txt' |
        Where-Object { -not (Test-Path -LiteralPath (Join-Path $build $_)) }
    if ($pack -and -not $missing) {
        $sources = 'CMakeLists.txt','cmake','common','modules','assets','engines/godot/common','engines/godot/nautilus',
                   'games/nautilus','engines/threejs/nautilus/config/camera.yaml','scripts/prepare_assets.py','scripts/merge_animations.py','scripts/retarget_animations.py'
        $newer = $sources | ForEach-Object { Get-ChildItem -LiteralPath (Join-Path $root $_) -Recurse -File } |
            Where-Object { $_.LastWriteTimeUtc -gt $pack.LastWriteTimeUtc } | Select-Object -First 1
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
