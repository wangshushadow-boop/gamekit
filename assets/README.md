# Game Kit 统一资源库

所有游戏共享 assets/，不在 games/ 下重复保存原模型。catalog.yaml 是唯一真实资源目录，保留 19 个 CC0 GLB 的原作者、授权、固定来源提交、Git blob SHA 与字节数。另有未引入资源包的授权登记；未购买或不允许独立再分发的包不下载、不发布。

目录按 characters、animals、vegetation、environments、buildings、furniture、weapons、spacecraft、animations、textures、audio 等类别组织。模型使用稳定全局 ID，例如 characters.rogue。原始交换模型使用 GLB/glTF（米制、Y-up），游戏配置仅引用 ID、指定表现尺寸与方向，适配层处理加载、动画和引擎转换。物理与游戏规则不由视觉网格决定。

## 本地文件与发布

catalog.yaml 的 source_path 相对 assets/；模型二进制由用户手动准备，不提交 Git。已有 build/art-cache/<blob_sha>.glb 和 build/web/site/nautilus/art 下有效文件会在构建中复用并归档到对应 assets 分类。缺失时仅打印 curl 命令；本地脚本不联网。发布时只复制该游戏 presentation.yaml 所引用的模型，生成运行时 catalog.json（含语义键、全局 ID、文件名和游戏表现尺寸），不复制无关模型。原站点及旧缓存路径兼容。资源库/表现配置采用 JSON 兼容的 YAML 流式语法，允许整行注释，由 Python 标准库解析，不增加依赖。

## 授权来源

catalog.yaml 是资源来源清单（并非游戏业务 YAML），记录作者原始授权页面、来源仓库、固定提交、Git blob SHA、原始字节数与表现尺寸。第三方仓库只用于取得有明确 CC0 来源的已转换 GLB，不继承仓库代码的 MIT 等授权。Nature GLB 来源的原始许可记录位于 `public/assets/world/quaternius/licenses/Stylized_Nature_MegaKit_Standard_LICENSE.txt`；showcase 的 `LICENSES.md` 记录对应 CC0 包；KayKit 仓库 LICENSE.txt 为 CC0。Ultimate Monsters 的 Bunny/Armabee 来自 space-ship 的 docs/ASSETS.md 所列 Poly Pizza CC0 转换模型；家具来自 hearth-webmcp 的 public/assets/CREDITS.md，逐项记录原始作者和 CC0。详见 [CC0](https://creativecommons.org/publicdomain/zero/1.0/)。
COZY FARM 需要合法购买；本次不购买、不下载。Low Poly Farm 禁止独立资产再分发，不进入公开仓库或静态发布包。其余未接入包待真实玩法需要再补。没有使用付费额外版或 Source 专用 shader。

引擎间资源导入尚未完成实际验收。旧 manifest.example.yaml 仅是规划示例，不是运行时清单。

## KayKit 独立人形动作库（01）

选用 KayKit Character Animations Free 1.1，作者 Kay Lousberg，CC0-1.0，官方来源 https://kaylousberg.itch.io/kaykit-character-animations 。六个 Rig_Medium GLB 来自 NoLimitNexus/game-models 的固定提交 d188ebf93ceb3c4b95ba9bc6b1856cd1fd34915d；授权文件 licenses/kaykit-character-animations.txt。只引用作者原版 CC0 动作组，不引用该仓库自制 Ours 动作。原始文件由现有 prepare_assets.py 校验并手动准备。玩家动画引用在 presentation.yaml 中，构建时合并同骨骼轨道为 player-animated.glb；不提交派生资源，不增加运行时下载。
