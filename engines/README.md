# 引擎实现

[游戏业务](../games/README.md)定义规则、状态和对外接口。本目录负责将这些能力接入具体引擎。引擎之间独立构建，共用根目录的[资源库](../assets/README.md)。

| 引擎 | 通用能力 | Nautilus |
| --- | --- | --- |
| Godot | [输入与通用适配](godot/common/) | [桌面客户端、原生扩展和导出](godot/nautilus/README.md) |
| Three.js | [WASM 绑定、输入与渲染](threejs/common/) | [网页客户端和联机界面](threejs/nautilus/) |

新增游戏时，将引擎专用代码放在 `engines/<engine>/<game>/`。跨游戏复用的引擎能力放在同一引擎的 `common/`，引擎无关的计算和数据结构留在公共层或基础模块。

Three.js 的[示例页面](threejs/examples/README.md)与[验证脚本](threejs/tests/)独立存放。原生的单模块接入、跨模块测试及压测见[仓库级验证](../tests/README.md)。
