# Nautilus 美术资源（方案 B）
主美术：Quaternius Stylized Nature MegaKit Standard（免费版）。辅助：KayKit Adventurers、Furniture Bits、Quaternius Ultimate Monsters、Animated Animals、Cute Fish、Furniture Pack、Ultimate Space Kit。补充同作者 CC0 Medieval Village Pack 的长椅和小屋，以匹配现有建造玩法。其余已选资源登记在 catalog.json，未取得或未用于当前玩法的资源不进入发布目录。

catalog.json 是资源来源清单（并非游戏业务 YAML），记录作者原始授权页面、来源仓库、固定提交、Git blob SHA、原始字节数与表现尺寸。第三方仓库只用于取得有明确 CC0 来源的已转换 GLB，不继承仓库代码的 MIT 等授权。Nature GLB 来源的原始许可记录位于 `public/assets/world/quaternius/licenses/Stylized_Nature_MegaKit_Standard_LICENSE.txt`；showcase 的 `LICENSES.md` 记录对应 CC0 包；KayKit 仓库 LICENSE.txt 为 CC0。Ultimate Monsters 的 Bunny/Armabee 来自 space-ship 的 docs/ASSETS.md 所列 Poly Pizza CC0 转换模型；家具来自 hearth-webmcp 的 public/assets/CREDITS.md，逐项记录原始作者和 CC0。详见 [CC0](https://creativecommons.org/publicdomain/zero/1.0/)。

在仓库根目录执行 `python3 scripts/prepare_nautilus_art.py --check` 检查本地缓存；缺失或损坏时打印每个 GLB 的 curl 命令，由用户手动执行。也可通过 `python3 scripts/prepare_nautilus_art.py --print-commands` 仅输出命令文本。资源准备齐全后运行 `python3 scripts/prepare_nautilus_art.py --output build/web/site/nautilus/art`，只检查 blob hash、大小、GLB 文件头并复制本地文件。复用 build/art-cache 以及已发布目录中的有效 GLB，构建产物不提交。旧 fetch_nautilus_art.py 是兼容入口，不再联网。缺失文件构建失败；加载器单个模型失败时保留原几何占位并报告错误。

COZY FARM 需要合法购买；本次不购买、不下载。Low Poly Farm 禁止独立资产再分发，不进入公开仓库或静态发布包。其余未接入包待真实玩法需要再补。没有使用付费额外版或 Source 专用 shader。
