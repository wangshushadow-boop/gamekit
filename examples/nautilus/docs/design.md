# Nautilus 游戏级接口

## 边界

Nautilus 是 Game Kit 的游戏组合示例，而非新增通用模块。纯 C++20，直接依赖六个模块的公开 C++ API。Game 拥有全部会话生命周期；角色、背包、装备权威状态归对应模块，球面 Pose、动物行为、作物、固定时间步与输入队列归 Game。AI 只接收球面候选数值、返回目标和决策；具体行为与运动由 Game 执行。渲染只消费值快照。无引擎类型、无 DOM、无网络依赖。原有 JavaScript 业务实现已删除。

## C ABI

| 接口 | 用途 |
| --- | --- |
| nautilus_create / destroy | 从指定 UTF-8 数据目录加载 YAML 并创建/释放世界 |
| nautilus_submit_input | 更新连续输入，按顺序提交单次动作（最多 64 条） |
| nautilus_update | 推进实际经过的毫秒，内部固定 20ms 步，最大 10 步 |
| nautilus_pause | 清除输入与积压，不推进世界 |
| nautilus_get_snapshot | 角色、属性、位姿、作物数、消息及模拟步 |
| nautilus_get_bushes | 批量读取果丛快照 |
| nautilus_read_events | 消费消息事件队列（128 条，溢出丢弃最旧事件） |
| nautilus_save / restore | 导出持久状态、验证并原子替换整个会话 |

create 同时加载配置，不需要额外 load_config API。所有接口串行调用，C ABI 不跨边界抛异常。调用者分配正确对齐、不重叠的输出缓冲区。snapshot 的 4 个角色固定顺序（玩家、兔、两只兽），角色 ID 为当前会话 uint64_t，死亡重生后更新；果丛以快照数组表示。先查询 bush_count，再读取果丛；不足返回错误且不写出。读取不应与更新并发。

布局（字节）：actor 80，snapshot 432，bush 32，save_header 80，event 16。位置 p 为单位法向量，f 为单位切向，radius/height 米，swing/ready 秒。输入 walk/steer -1..1，flags 为位掩码，action 为单次操作。seed 控制游戏内部随机采样；不保证不同工具链浮点逐位一致。

## 存档

存档 v1 包含 p/f、生命、浆果数量、亲密度、果丛位置和剩余成熟时间；不保存当前实例 ID、动物瞬时行为或 RNG 状态。C++ 校验版本、数值、姿态、容量后重建候选会话并替换，失败时保留原会话。浏览器仍使用原 localStorage key 和 JSON 字段，只做格式编解码；原生引擎可用其他序列化方式。果丛限制 4096，超限存档拒绝；亲密度限制为 JS 安全整数。重建会话后实例 ID 仅在新会话内有效。

## 配置与测试

world.yaml 严格验证键、类型、版本及数值；角色物品装备模板继续使用原加载器；combat.yaml 由构建复制/嵌入共享 Combat 模板。原生、WASM、网页使用相同逻辑源文件。场景装饰与镜头数学仍为引擎适配专属。当前单线程，不实现完整存档历史、渲染插值、其他引擎插件。

## Economy 扩展

不改变旧 snapshot（432 字节）与 save_header（80 字节）布局。新增 nautilus_get_shop（80 字节）、nautilus_save_v2/restore_v2（120 字节），动作 5..9 购买浆果、出售浆果、购买种子、购买钢工具、穿戴钢工具。旧 v1 入口初始化默认经济状态；v2 检查金币总量、库存容量和工具状态，在候选会话内重建，成功后交换。浏览器保留旧存档键，识别 v1/v2 并写入 v2。购买与穿戴是两个独立操作，装备状态由 Equipment 管理；游戏保存当前工具选择和所有权，不保存实例 ID 或完整流水。

## v0.2 家园扩展

- home.cpp 管理固定资源点、制作、建造、回收与昼夜；Inventory 仍是材料、成品唯一权威。world.yaml 配置配方数量和周期。摆放只处理球面距离和占地，不是完整物理系统。
- nautilus_create_world 接收宿主分配的玩家/星球 ID，实体 ID 仍由各实例管理。当前只有一个玩家一个星球，没有联机权限、跨星球转移或全局 ID 服务。
- 新增 nautilus_get_home (216 字节)、nautilus_get_buildings (64 字节/行)、nautilus_save_v3 / restore_v3 (208 字节头)，保留旧接口布局。v3 存档验证身份、资源时间、唯一建筑 ID、占地、容量，候选世界成功后才交换。旧存档初始化新增部分。
- 资源点固定 4 个，建筑最多 128；成品先通过 Inventory.add 的容量检查，成功后扣已预检的原料，避免失败消耗。摆放/回收交换成品与建筑，失败保持原有数量。
- Three.js 只依据快照生成资源与建筑及光照，不能直接修改业务状态。昼夜为模拟时间而非真实时间。
