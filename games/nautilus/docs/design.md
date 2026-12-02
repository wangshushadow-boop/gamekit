# Nautilus 当前业务接口

Nautilus 仅采用引擎无关的 Universe → Game → 六个 Game Kit 模块的结构。当前开发版不维护历史格式和兼容 ABI。详细宇宙、所有权、存档和天气见 [universe-design.md](universe-design.md)。

## C ABI

| 接口 | 职责 |
| --- | --- |
| nautilus_create_universe / nautilus_destroy | 创建、释放当前宇宙会话（四种初始星球风格） |
| nautilus_submit_input / nautilus_update / nautilus_pause | 提交输入；20ms 固定步，最多 10 步补算；暂停清空输入 |
| nautilus_get_snapshot / get_bushes / read_events | 活动星球角色、状态及事件快照 |
| nautilus_get_shop / get_home / get_buildings | 玩家经济、家园、建筑快照 |
| nautilus_get_player_attributes / get_player_inventory | 真实角色有效属性、背包/工具袋实例、装备槽及金币只读快照 |
| nautilus_get_planet / get_terrain / get_resources | 星球元数据、确定性地形、16 个资源点 |
| nautilus_get_universe / get_planets / get_weather | 玩家当前位置、家园、全局时间、星球目录与独立天气 |
| nautilus_travel | 访问、认领/搬家、放弃 |
| nautilus_save_universe / restore_universe | 当前分离数据 YAML 存档；候选会话验证成功后交换 |

所有调用串行，快照是值复制；先查询行数再提供缓冲区。角色行 80 字节、活动快照 1400 字节（最多 16 行角色，以 actor_count 为准）、背包商店 80 字节、家园 56 字节、星球状态 32 字节、资源行 40 字节、建筑行 64 字节、目录行 56 字节、宇宙状态 40 字节、天气 48 字节。WASM JS 解码与同一头文件同步。

## 权威数据

Game 通过通用模块管理玩家属性、背包、装备、经济及 AI/战斗规则；星球持有地形、资源、建筑和果丛。Universe 管理所有权与统一模拟时间。PlayerData 和 PlanetProgress 直接捕获、验证和恢复，不经过其他存档结构；每颗活动星球使用相同气候模板和 WeatherSystem，天气、温度、昼夜只由 Seed/ID/宇宙时间计算，不额外保存天气循环计时器。无历史格式迁移、特殊平坦星球或旧接口分支。平台层负责显示、输入、文本存档读写。

## 配置

world.yaml 定义游戏数值，不再定义昼夜长度；四个 climate/*.yaml 分别控制昼夜和气候。planet/*.yaml 控制生成规则，universe.yaml 管理目录与所有权。当前 schema_version、generator_version 仅用于严格校验，不用于运行时版本分支。配置变更导致存档不匹配时，开发阶段重新创建宇宙。

## 主动作与次动作

`nautilus_submit_input` 的 PRIMARY_ACTION=3 是单次指令；SECONDARY=4 是持续输入标志。主动作读取 EquipmentManager 主手槽，挥动到命中时优先判定生物攻击，未命中则采集前方 90° 锥内且可达的最近木材或石料，使用统一背包与资源冷却逻辑。没有目标正常挥空。次动作按住防御，松开解除，复用格挡/速度规则。未来可由装备与交互目标扩展动作语义。鼠标锁定和相机控制只属于适配层，不写入存档。

## 人物属性与背包视图

player_view.cpp 组合 CharacterManager、InventoryManager、EquipmentManager、EconomyManager 的公开查询结果，不保存新的业务状态。属性行 32 字节；背包头部 64 字节（真实两容器的容量、已用槽位、重量和金币），物品行 176 字节（uint64 实例 ID、数量、有符号 slot、UTF-8 定义 ID/名称/类别）。slot=-1 为材料背包，-2 为工具袋，0..6 对应真实装备槽。已装备物品不计入背包容量及列表，当前主手定义由 Game 的实际工具状态关联，不读取装备私有容器。调用者先查询数量再批量读取；所有操作串行。等级、额外服装、任意换装和拖拽不在当前玩法范围。钢制工具仍通过已有 EQUIP_TOOL 命令换装，存档无修改。

## 地表障碍碰撞

`collision.cpp` 从星球 Seed 和地形生成静态实体目录；`nautilus_get_scenery` 在进入星球时读取一次（行宽 40 字节）。房屋、岩石、树干、桌椅、飞船使用 world.yaml 中独立球面足迹半径，资源点与自建建筑复用同一碰撞规则。人物半径与障碍半径相加；移动按最多 0.08 米的小步推进，撞到障碍时停止，允许转向、后退以及从重叠位置向外脱离。跳跃当前不穿越任何硬障碍；花草、果丛、动物和树冠不做刚体碰撞。资源冷却不删除碰撞。建造校验使用相同足迹避免重叠。Three.js 不再自行生成硬障碍或因相机视线遮挡隐藏它们，远景 LOD 仍保留。碰撞足迹是配置化圆形近似，不是逐三角形网格碰撞。

## P0 空间查询与局部移动

框架 common/include/gamekit/spatial 仅定义接口；C ABI 注册同步查询提供者。每个固定步动作处理后重建权威障碍列表，玩家、NPC 走动、逃跑、冲撞共用球面局部移动策略；玩家及冲撞不绕障，普通动物及逃跑试探方向绕障，冲撞撞到任意硬障碍眩晕。候选提供真实夹角、硬障碍遮挡与局部可行步标记，攻击不能穿越硬障碍。觅食感知范围缩至 12 米，原有全向感知、行为优先级不变。首版不保证全局可达，不接入完整 NavMesh 或角色间碰撞；完整地形/模型遮挡不在范围。存档格式不变。

## 新家园试玩物资及原住生物

world.yaml 的 starter_* 配置只在用户创建新宇宙时发放，普通工具保持主手装备、钢制工具在工具袋；两种工具均可切换，不复制装备实例。原存档及旅行不发放。wild_rabbits/wild_beasts 控制额外生物数量，默认共 3 兔、7 壳角兽。额外生物使用各自 Seed 出生点，避开水域、硬障碍和其他出生点；复用已有角色、战斗、逃跑、归巢和复活流程。仅原始绒耳兔支持既有喂养/跟随，其他兔子为野生生物。原住生物当前为中立/反击，不新增驯化或新物种。未找到合法位置时少量刷新而非重叠生成。

## 完整装备首版

使用现有 EquipmentManager 的七槽原子穿脱/换装接口；背包实例 ID 通过游戏 C API 同步提交。新建家园默认主手普通工具、副手木盾、皮盔、铁甲、护腿、皮靴、旅人戒指，背包另有钢制工具、铁剑、战斧、猎弓、皮甲。物品与属性配置由 templates/inventory、templates/equipment 提供；装备袋容量由 world.yaml 控制。主手为空不攻击；普通工具、钢制工具和战斧可采集，剑近战，猎弓用配置化 10 米直接命中规则（无箭矢、弹道、弹药）。防御与体力修正由 Character 计算。装备快照最后 32 位为 equipment_mask；存档 schema_version=2，使用 gear_owned/gear_equipped 保存定义集合，校验槽位冲突，旧格式不迁移。客户端读取 games/nautilus/config/gear_visual.yaml 的程序化占位表现，手持物绑定骨骼，防具为非蒙皮部件；正式 GLB 装备资源与动画另行验证。背包物品拖入对应装备槽穿戴或换装；拖回背包区域卸下。空装备槽显示对应类型的浅棕色轮廓，穿戴后替换为实际物品彩图；空背包格无图标。Godot 物品与槽位独立 SVG 纹理，开发目录首次使用时直接解码源文件，导出包读取已导入纹理，验证全部图标像素非空与未导入资源加载；Three.js 使用相同图形。快照 target_slot 提供规则定义的目标槽，C API 重新验证拖放目标和物品实例，错槽或无效实例不改变任何属性或归属。存档格式不变。

## 自由背包

world.yaml 配置 bag_count=3、bag_slots=30 与单包重量上限。所有玩家容器允许任意物品。移动/交换/部分合并由 InventoryManager 处理；装备从任意包穿戴，换下装备返回来源格，卸下可指定目标格，已有兼容装备可交换。采集、购买优先已有同种物品的包，之后尝试其他包；制作、种植、卖出从全部背包查找材料。存档 v3 保存每个堆的定义、数量、包号、格号及名称；旧存档不迁移。背包名最长 63 UTF-8 字节，禁止控制字符。
