# 本地依赖准备（无自动下载）

本地项目脚本只检查依赖、构建、校验和复制文件、运行测试、启动本地站点。不自行执行 apt、npm install、emsdk install、git clone 或 curl 下载。Web CMake 不使用 FetchContent；缺失时提示并退出。GitHub 托管 CI 是独立的临时环境，保留显式依赖准备步骤，随后执行同样的本地构建脚本。

## 检查及构建

```bash
./scripts/linux/setup.sh --native
./scripts/linux/setup.sh --web
./scripts/linux/setup.sh --all
./scripts/linux/build.sh all
./scripts/linux/run_web.sh
```

setup 默认 --native，build 默认 all；build 在编译前调用对应检查。已有可用工具、依赖及美术缓存不需要重新下载。Windows 主机双击 `scripts/windows/run_nautilus_server.cmd`，玩家双击 `scripts/windows/run_nautilus_client.cmd` 加入。网页版从 WSL 使用上面的构建和启动命令。

## Nautilus 本机开发

| 用途 | Windows 客户端 + WSL 服务端 | Linux 桌面 |
| --- | --- | --- |
| 只检查和构建 | `scripts/windows/setup_dev.cmd` | `bash scripts/linux/setup_dev.sh` |
| 增量构建，再启动本机游戏、服务端和网页工具 | `scripts/windows/run_nautilus_dev.cmd` | `bash scripts/linux/run_nautilus_dev.sh` |
| 用另一名角色加入本机调试世界 | `scripts/windows/run_nautilus_guest.cmd` | `bash scripts/linux/run_nautilus_guest.sh` |
| 单独打开网页工具，支持停服后管理存档 | `scripts/windows/run_nautilus_config.cmd` | `bash scripts/linux/run_nautilus_config.sh` |

开发入口同时设置 `NAUTILUS_DEV=1` 并向 Godot 传递 `--dev`。登录界面会直接托管回环地址 127.0.0.1 上的本机世界，跳过局域网发现。管理通道就绪后自动打开浏览器。若未弹出，请复制终端中的完整链接，令牌只供自己使用。输入角色名进入世界，关闭游戏会停止本次托管及网页工具。普通入口不启动调试功能。

**开发与普通游玩共用存档**。在线启动使用 Godot 实际解析的 `user://nautilus-online.sqlite3` 和打包数据。独立网页入口默认读取 Windows 的 `%APPDATA%\Godot\app_userdata\Nautilus - Godot` 或 Linux 的 `$XDG_DATA_HOME/godot/app_userdata/Nautilus - Godot`（未设置时以 `~/.local/share` 为基目录）。不自动删除或迁移旧档。

原生测试和配置工具位于 `build/native`，Linux 服务端位于 `build/server`，Windows 导出和 Linux 客户端分别位于 `build/godot`、`build/godot-linux`。网页在 `build/web`，本地 SDK 在 `build/deps`。查看各自构建目录内的 `dev.log` 排查问题。世界启动失败时先确认 28777 和存档锁端口 28779 未占用，再检查服务端日志。网页工具使用 8765 端口。

### 首次准备 Linux 或 WSL

以下为手动命令。已有相同的 SDK 时跳过对应步骤。Windows 启动脚本会用默认 WSL 发行版运行 `bash scripts/linux/setup_dev.sh --server`，无需在 WSL 安装 Godot。Linux 桌面需额外准备 [Godot 客户端依赖](../engines/godot/nautilus/README.md#依赖与构建)，将 Godot 4.7.2 放入 PATH 或设置 `GODOT` 为可执行文件路径。

```bash
sudo apt install git build-essential cmake libyaml-cpp-dev libssl-dev libsqlite3-dev zlib1g-dev python3 python3-yaml
deps="$PWD/build/deps"
sdk="$deps/linux/sdk"
mkdir -p "$deps/linux"
git clone --depth 1 -b v25.2.10 https://github.com/google/flatbuffers.git "$deps/flatbuffers-25.2.10"
cmake -S "$deps/flatbuffers-25.2.10" -B "$deps/linux/fb-build" -DCMAKE_BUILD_TYPE=Release -DFLATBUFFERS_BUILD_TESTS=OFF -DCMAKE_INSTALL_PREFIX="$sdk"
cmake --build "$deps/linux/fb-build" --target install -j4
git clone --depth 1 --recurse-submodules --shallow-submodules -b v0.24.0 https://github.com/paullouisageneau/libdatachannel.git "$deps/linux/libdatachannel"
cmake -S "$deps/linux/libdatachannel" -B "$deps/linux/dc-build" -DCMAKE_BUILD_TYPE=Release -DNO_MEDIA=ON -DNO_EXAMPLES=ON -DNO_TESTS=ON -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX="$sdk"
cmake --build "$deps/linux/dc-build" --target install -j4
git clone --depth 1 -b v5.3.0 https://github.com/jrouwe/JoltPhysics.git "$deps/jolt-5.3"
cmake -S "$deps/jolt-5.3/Build" -B "$deps/linux/jolt-build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DINTERPROCEDURAL_OPTIMIZATION=OFF -DCMAKE_INSTALL_PREFIX="$deps/linux/jolt"
cmake --build "$deps/linux/jolt-build" --target install -j4
```

### 首次准备 Windows 客户端

在 x64 开发者 PowerShell 中使用与游戏相同的 MSVC 运行库。先按上节准备共用的 FlatBuffers 和 Jolt 源码。Windows 的 FlatBuffers 25.2.10 和 Zlib 安装前缀为 `build/deps/windows/sdk`。之后按 [Godot 构建说明](../engines/godot/nautilus/README.md#依赖与构建)配置 `build/godot`。

```powershell
$sdk = "$PWD/build/deps/windows/sdk"
cmake -S build/deps/flatbuffers-25.2.10 -B build/deps/windows/fb-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DFLATBUFFERS_BUILD_TESTS=OFF "-DCMAKE_INSTALL_PREFIX=$sdk"
cmake --build build/deps/windows/fb-build --target install
git clone --depth 1 -b v1.3.1 https://github.com/madler/zlib.git build/deps/windows/zlib
cmake -S build/deps/windows/zlib -B build/deps/windows/zlib-build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$sdk"
cmake --build build/deps/windows/zlib-build --target install
```

## 缺失时手动执行（以下均不是脚本自动执行的步骤）

Ubuntu/Debian 原生工具：

```bash
sudo apt install -y git build-essential cmake libyaml-cpp-dev python3 curl ca-certificates
```

需要 CMake 3.20+、C++20 编译器、yaml-cpp 0.7+。Web 构建需已安装并激活的 Emscripten SDK，推荐 4.0.15：

```bash
git clone --branch 4.0.15 https://github.com/emscripten-core/emsdk.git "$HOME/emsdk"
"$HOME/emsdk/emsdk" install 4.0.15
"$HOME/emsdk/emsdk" activate 4.0.15
source "$HOME/emsdk/emsdk_env.sh"
```

已经有 SDK 时不重复 clone；自定义路径设 EMSDK_DIR。SDK 管理的 Node.js 由上述手动 install 获取；也可自行安装系统 Node.js/npm。Web yaml-cpp 使用源码而非 x86 系统动态库：

```bash
mkdir -p build/deps
git clone --depth 1 --branch 0.8.0 https://github.com/jbeder/yaml-cpp.git build/deps/yaml-cpp
export YAML_CPP_SOURCE_DIR="$PWD/build/deps/yaml-cpp"
npm install --prefix build/web/deps --no-save --no-package-lock three@0.170.0
npm install --prefix build/web/wire --no-save --no-package-lock esbuild@0.25.12 flatbuffers@25.2.10 fflate@0.8.2
```

Web 网络绑定还需原生 `flatc` 25.2.10。可复用上节安装的 `build/deps/linux/sdk/bin/flatc`。

默认按 build/deps/yaml-cpp、build/web/_deps/yaml_cpp-src 顺序查找，旧 FetchContent 源码缓存可继续使用；可通过 YAML_CPP_SOURCE_DIR 指定已有目录。

美术资源：

```bash
python3 scripts/prepare_nautilus_art.py --check
python3 scripts/prepare_nautilus_art.py --print-commands
```

复制并手动执行输出的缺失 GLB 下载命令（目标为根 assets/ 各分类目录）。已有 build/art-cache 哈希缓存、有效的已发布 GLB 也会复用；全部校验通过后构建自动归档到根资源库并按 games/nautilus/config/presentation.yaml 发布，不联网。旧下载脚本路径继续作为兼容入口。
通用发布工具支持 `python3 scripts/prepare_assets.py --presentation <游戏表现配置> --output <发布目录> --check`，不依赖具体引擎。

若需手动运行浏览器测试，还需自行准备 Playwright 和 Chromium：

```bash
npm install --prefix build/web/deps --no-save --no-package-lock three@0.170.0 playwright@1.51.1
build/web/deps/node_modules/.bin/playwright install --with-deps chromium
```

一般游戏运行不需要 Playwright。

## 目录迁移后的构建

Web 总装配入口改为仓库根目录，旧 `build/web/CMakeCache.txt` 不再使用，新 CMake 二进制目录为 `build/web/cmake`。站点仍在 `build/web/site`；已有 `build/web/deps`、`build/web/_deps/yaml_cpp-src`、`build/art-cache` 都保留，不需要删除旧目录或重新下载。

手动配置（本地依赖已准备）：
```bash
emcmake cmake -S . -B build/web/cmake -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_WEB_SITE_DIR="$PWD/build/web/site"
cmake --build build/web/cmake -j
```

独立构建通用 WASM 可另外配置 `-DGAMEKIT_BUILD_GAMES=OFF -DGAMEKIT_BUILD_EXAMPLES=OFF`，使用单独的二进制/发布目录避免混入旧产物。直接 CMake 不执行 JS vendor 和美术复制，完整站点请使用 build.sh。原生只构建模块可使用 `cmake -S . -B build/core -DGAMEKIT_BUILD_GAMES=OFF`。
