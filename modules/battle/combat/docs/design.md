# Combat 设计

## 职责与所有权

核心仅接收只读规则和数值输入。宿主负责时钟、候选查询、合法性、接触采样、随机序列、命中去重和资源写入。计算过程不分配内存，不持有角色、世界或可变全局状态。不同线程可共享只读输入，输出缓冲区必须独立。

| 接口 | 职责 |
| --- | --- |
| `valid_rule` | 校验规则范围、阶段开关与减伤顺序 |
| `calculate_hit` | 根据几何数据或外部接触结果进行命中判定 |
| `calculate_damage` | 计算倍率与暴击后的原始伤害 |
| `calculate_defense` | 按配置顺序处理护甲、抗性和格挡 |
| `resolve_attack`、`resolve_attacks` | 复用同一行结算逻辑，批量调用仅校验一次共享规则 |

C++ 入口为 `combat.hpp`，也可以单独包含各阶段的头文件。C 入口为 `combat_api.h`，计算接口使用 `combat_` 前缀。两种语言共享固定宽度结构布局，调用方负责对齐且互不重叠的输入输出缓冲区。计算接口不抛异常。

## 可选配置

C++ 可用 `load_template` 读取文件，也可用 `parse_template` 读取组合配置中的单个 YAML 节点。两者复用同一套校验，返回 `TemplateResult`，其中包含错误码与配置值。C 接口用 `combat_create_context` 创建模板集合，用 `combat_load_template` 加载文件，用 `combat_get_rule` 按 ID 复制规则。模板 ID 不可重复。宿主协调加载与读取，调用 `combat_destroy_context` 后已取出的规则仍可独立使用。计算和批量循环均无需上下文或 YAML 解析器。

## 数据及计算契约

YAML 字段与 CombatDefinition / Rule 逐级一致。规则必须声明 `stages` 和 `mitigation`。前者分别启用 hit、scale、critical，按固定次序执行。关闭命中时按命中处理，关闭倍率时用原始攻击力，关闭暴击时不触发暴击。Nautilus 的接触判定要求开启 hit。后者按列表顺序组合 armor、resistance、block，可省略任意项。空列表跳过减伤。阶段不可重复，C 接口未使用的尾项填零。严格拒绝未知/重复/缺失字段、非法值及多文档；模板 ID 最多 63 个 ASCII 标识字符。规则拷贝可按具体攻击覆盖，不共享可变状态。以下公式采用全部阶段和示例模板的减伤次序。

- 命中：GEOMETRY 模式要求 distance_m <= range_m 且绝对 angle_deg <= half_angle_deg；EXTERNAL 模式使用 external_hit（0/1），忽略几何字段。两种模式均要求 hit_roll < hit_probability。输入距离、角度由调用者或引擎提供。
- 原始伤害：attack × damage_multiplier × (暴击时 critical_multiplier，否则 1)。暴击条件 critical_roll < critical_rate。
- 护甲：attack_minus_defense 为 max(0, raw_damage - defense)；armor_ratio 为 raw_damage × armor_scale/(armor_scale+defense)。
- 最终伤害：护甲后伤害 × (1-resistance)，若该值大于零且 block_roll < block_rate，再乘 block_damage_multiplier。damage_reduction = raw_damage - final_damage。

所有攻击数值有限且非负，概率、抗性与格挡剩余倍率 0..1，随机采样 [0,1)，暴击倍率 >=1，armor_scale>0。调用者负责随机种子；外部已完成全部命中判定时设置 hit_probability=1。使用 double 中间计算并校验 float 溢出。综合未命中返回 hit=0 和零伤害；所有输入字段仍按适用规则校验。综合单次错误返回错误码并在可写结果中标明（空指针除外）；批量顶层错误不写出，单行错误只影响本行。批量结果不累加生命值，不自动处理同一目标多次受击或死亡顺序，由业务层负责。

## ABI 与接入

`Rule` 和 `AttackInput` 均为 48 字节，后者的命中、伤害、防御偏移依次为 0、20、28。`AttackResult` 为 28 字节。C 接口提供 `combat_get_attack_input_stride` 和 `combat_get_attack_result_stride`，WASM 适配器以小端读取数据。

Nautilus 负责选择目标和采样接触，按实际攻击调整规则副本，调用 Combat 后向 Character 提交负的最终伤害。Character 处理生命值上下限和死亡，游戏层按提交前后的生命差生成反馈。网页示例采用相同流程，各 WASM 实例只交换数值。

Spatial 提供 XZ 平面圆形与扇形候选筛选，宿主按需调用。Combat 的几何命中只判断单次输入中的距离和角度，不访问空间索引。

## 验收范围

核心用例覆盖各计算阶段、无效输入、溢出和单次与批量结果的一致性。可选配置和 C 接口有独立用例。批量基准使用 100、1000、10000、100000 行输入，统计计算耗时，不计入场景查询、角色写入、动画或跨语言调用。
