# 本地依赖准备（无自动下载）

本地项目脚本只检查依赖、构建、校验和复制文件、运行测试、启动本地站点。不自行执行 apt、npm install、emsdk install、git clone 或 curl 下载。Web CMake 不使用 FetchContent；缺失时提示并退出。GitHub 托管 CI 是独立的临时环境，保留显式依赖准备步骤，随后执行同样的本地构建脚本。

## 检查及构建

```bash
./scripts/setup.sh --native
./scripts/setup.sh --web
./scripts/setup.sh --all
./scripts/build.sh all
./scripts/run_web.sh
```

setup 默认 --native，build 默认 all；build 在编译前调用对应检查。已有可用工具、依赖及美术缓存不需要重新下载。Windows 主机双击 `scripts/run_nautilus_server.cmd`，玩家双击 `scripts/run_nautilus_client.cmd` 加入。网页版从 WSL 使用上面的构建和启动命令。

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
```

默认按 build/deps/yaml-cpp、build/web/_deps/yaml_cpp-src 顺序查找，旧 FetchContent 源码缓存可继续使用；可通过 YAML_CPP_SOURCE_DIR 指定已有目录。

美术资源：

```bash
python3 scripts/prepare_nautilus_art.py --check
python3 scripts/prepare_nautilus_art.py --print-commands
```

复制并手动执行输出的缺失 GLB 下载命令（目标为根 assets/ 各分类目录）。已有 build/art-cache 哈希缓存、有效的已发布 GLB 也会复用；全部校验通过后构建自动归档到根资源库并按 games/nautilus/templates/presentation.yaml 发布，不联网。旧下载脚本路径继续作为兼容入口。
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
