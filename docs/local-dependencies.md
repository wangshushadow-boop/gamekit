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

setup 默认 --native，build 默认 all；build 在编译前调用对应检查。已有可用工具、依赖及美术缓存不需要重新下载。Windows WSL 双击 run_nautilus.cmd 同样遵循检查；open_web.py 只访问本机 8081。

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

复制并手动执行输出的缺失 GLB 下载命令。缓存 build/art-cache；有效的已发布 GLB 也会复用。全部校验通过后构建自动复制，不联网。

若需手动运行浏览器测试，还需自行准备 Playwright 和 Chromium：

```bash
npm install --prefix build/web/deps --no-save --no-package-lock three@0.170.0 playwright@1.51.1
build/web/deps/node_modules/.bin/playwright install --with-deps chromium
```

一般游戏运行不需要 Playwright。
