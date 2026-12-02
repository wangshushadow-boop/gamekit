# 方案 B — Nautilus 美术接入
目标：低多边形、柔和自然色彩与原创星球风格。优先使用 Quaternius 自然植被，搭配适合当前玩法的动物、家园、角色与宇宙资源，不直接复制现有商业游戏的角色或商标。

## 资源绑定
- 林地：CommonTree_1/2、灌木和花群；冰雪：Pine_1；沙漠：DeadTree_1；共用岩石。地形继续使用 C++ 生成的样本，不使用美术模型决定游戏逻辑。
- 玩家：Quaternius UAL1 Standard 人形；绒耳兔：Bunny；壳角兽：Armabee，冰雪用 Stag。模型外形暂时作为角色占位造型，不改变战斗规则。动画优先匹配 idle、walk、run、attack、jump。
- 家园：Medieval Village House_3 与 Bench_1；海洋小屋使用 Space Kit 模型。桌椅为静态装饰。飞船、远景星球和鱼只是表现对象。
- 当前版本仅接入清单中的 19 个模型；完整资源包、室内装修、钓鱼、真实飞船、更多工具和物品图标等按后续玩法需求补齐。COZY FARM 未购买，Grimnir 禁止独立分发，不导入。

## 边界与验收
根 assets/catalog.yaml 保存唯一资源元数据和原模型位置；games/nautilus/templates/presentation.yaml 记录语义角色与全局 ID、表现高度、方向修正。最终 Three.js 产品的 art.js 只选择发布清单，可复用的 glTF 加载、克隆和动画实现位于 adapters/threejs/common/rendering/art-loader.js。尺寸按模型包围盒统一到米，保持球面朝向；材质和网格共享，骨骼角色独立动画状态。所有文件需事先手动准备，构建时只做 Git blob 校验及本地复制；缺失则打印手动下载命令，不自动下载。没有运行时外链，不改变 C++、六模块、当前宇宙存档或网络协议。当前重复静态网格仍是对象实例共享资源，未使用 InstancedMesh；性能需实测，后续按数据做批处理、LOD 与纹理压缩。

浏览器 smoke 验证模型加载 19/19 和既有选星、采集、商店、摆放与存档回归。模型朝向、质感、角色比例需人工确认；不宣称已经达到最终美术品质。
