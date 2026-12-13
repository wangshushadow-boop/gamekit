# Game Kit 统一资源库

所有游戏共享 assets/，不在 games/ 下重复保存原模型。catalog.yaml 是唯一真实资源目录，登记所用 CC0 GLB 的原作者、授权、固定提交或官方 Standard 包来源、Git blob SHA 与字节数。另有未引入资源包的授权登记；未购买或不允许独立再分发的包不下载、不发布。

目录按 characters、animals、vegetation、environments、buildings、furniture、weapons、spacecraft、animations、textures、audio 等类别组织。模型使用稳定全局 ID，例如 characters.quaternius_mannequin。原始交换模型使用 GLB/glTF（米制、Y-up），游戏配置仅引用 ID、指定表现尺寸与方向，适配层处理加载、动画和引擎转换。物理与游戏规则不由视觉网格决定。

## 本地文件与发布

catalog.yaml 的 source_path 相对 assets/；模型二进制由用户手动准备，不提交 Git。已有 build/art-cache/<blob_sha>.glb 和 build/web/site/nautilus/art 下有效文件会在构建中复用并归档到对应 assets 分类。缺失时打印手动获取命令；本地脚本不联网。发布时只复制该游戏 presentation.yaml 所引用的模型，生成运行时 catalog.json（含语义键、全局 ID、文件名和游戏表现尺寸），不复制无关模型。原站点及旧缓存路径兼容。资源库/表现配置采用 JSON 兼容的 YAML 流式语法，允许整行注释，由 Python 标准库解析，不增加依赖。

## 授权来源

冰雪星球使用 Rob Tuytel 的 [Snow 02](https://polyhaven.com/a/snow_02) 粉雪与 [Snow 04](https://polyhaven.com/a/snow_04) 泥雪、tevy 的 [Lake Ice](https://tevy.dev/materials/ice) v1，以及 Quaternius 的 [Pine Tree with Snow](https://poly.pizza/m/17vQv2X5rh) 和 [Rock Snow](https://poly.pizza/m/eZRzCg5BcR)。五款素材均为 CC0，地表采用 1K 贴图。各文件来源和校验值登记在 catalog.yaml，由 `--scene-assets --print-commands` 输出缺失资源的手动下载命令。

沙漠使用 tevy 的 [Desert Sand](https://tevy.dev/materials/desert-sand) v1（1K KTX2 颜色与 OpenGL 法线）、Mint 的 [Desert Sandstone Rock](https://mint.gg/free-3d-models/desert-sandstone-rock) 和 Quaternius 的 [Cactus](https://poly.pizza/m/HsEJgRLQWX)。三者均为 CC0；与海岛共用已登记的棕榈。目录记录各文件地址和 MD5，使用同一套 `--scene-assets --print-commands` 和 `--scene-assets --check` 离线准备流程。

海岛采用 Rob Tuytel 的 [Coast Sand 01](https://polyhaven.com/a/coast_sand_01)、Quaternius 的 [Palm Trees](https://poly.pizza/m/VYslw9DEi6) 与 ProcTexture 的 [Ocean Normal Map](https://proctexture.com/textures/water/normal-maps/ocean-normal-map)，三者均为 CC0。1K OpenGL 水纹 PNG 由作者页面直接导出并随仓库保存。沙地与五株棕榈使用目录中记录的原文件和校验值，与森林素材共用手动准备命令。

森林地表采用 eye-candy.xyz 的 [Forest Floor](https://polyhaven.com/a/forest_floor)；四株蕨类来自 Rico Cilliers 与 Rob Tuytel 的 [Fern 02](https://polyhaven.com/a/fern_02)。两者均为 Poly Haven CC0，使用 1K 文件。完整 glTF、缓冲、纹理及独立透明遮罩按全局 ID 登记在 catalog.yaml。首次准备 Godot 客户端时执行 `python scripts/prepare_assets.py --scene-assets --print-commands`，手动执行输出的下载命令，再用 `--scene-assets --check` 核对原文件。

catalog.yaml 是资源来源清单（并非游戏业务 YAML），记录作者原始授权页面、来源仓库、固定提交、Git blob SHA、原始字节数与表现尺寸。第三方仓库只用于取得有明确 CC0 来源的已转换 GLB，不继承仓库代码的 MIT 等授权。Nature GLB 来源的原始许可记录位于 `public/assets/world/quaternius/licenses/Stylized_Nature_MegaKit_Standard_LICENSE.txt`；showcase 的 `LICENSES.md` 记录对应 CC0 包；KayKit 仓库 LICENSE.txt 为 CC0。Ultimate Monsters 的 Bunny/Armabee 来自 space-ship 的 docs/ASSETS.md 所列 Poly Pizza CC0 转换模型；家具来自 hearth-webmcp 的 public/assets/CREDITS.md，逐项记录原始作者和 CC0。详见 [CC0](https://creativecommons.org/publicdomain/zero/1.0/)。
COZY FARM 需要合法购买；本次不购买、不下载。Low Poly Farm 禁止独立资产再分发，不进入公开仓库或静态发布包。其余未接入包待真实玩法需要再补。没有使用付费额外版或 Source 专用 shader。

引擎间资源导入尚未完成实际验收。旧 manifest.example.yaml 仅是规划示例，不是运行时清单。

## Quaternius 主角与动画

主角使用 Universal Animation Library Standard 的人形和基础动作，另从 Universal Animation Library 2 Standard 合入剑击、格挡和砍树。两份免费包均为 CC0 1.0，来源与内容哈希见 catalog.yaml，作者许可见 quaternius-ual-license.txt。

战斧首段轻击使用 `Axe_Chop`。构建时从 `TreeChopping_Loop` 复制身体动作，在右手腕旋转轨道上加入向前下压和收腕的关键帧。可见角色和武器扫掠共用这段动画。网页配置工具中的 `clip_contact_phases.axe_chop` 控制战斧开始判定接触的时机。

在新环境运行 `python scripts/prepare_assets.py --print-commands` 可查看缺失资源的手动准备命令。也可以从作者下载两代 Standard ZIP，将 Unreal-Godot 目录中的 UAL1_Standard.glb 放在 assets/characters/quaternius/，将 UAL2_Standard.glb 放在 assets/animations/quaternius/。

## KayKit 方向性闪身

KayKit Character Animations Free 1.1，作者 Kay Lousberg，CC0 1.0。原始 `Rig_Medium_MovementAdvanced.glb` 使用固定提交及 Git blob 哈希登记在 catalog.yaml；来源仓库同时保存作者原许可。四个 Dodge 动作源时长 0.375 秒，源文件包含根位移，离线重定向时移除根运动及水平骨盆位移，仅保留垂直起伏和旋转。目标为现有 Quaternius UAL 骨架，构建不会联网，不替换角色网格、装备挂点或原动作库。原始 GLB 不提交，使用 prepare_assets.py --print-commands 手动准备。

作者许可：[KayKit](https://kaylousberg.com/game-assets/character-animations)；[许可原文](https://github.com/NoLimitNexus/game-models/blob/d188ebf93ceb3c4b95ba9bc6b1856cd1fd34915d/licenses/kaykit-character-animations.txt)。
