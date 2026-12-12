# Combat v0.1 — 引擎无关战斗计算库

## 定位与边界

由游戏业务、Unreal GAS 或其他引擎战斗系统主动调用的独立计算库。无 Character、Inventory、Equipment 依赖；无角色注册、战斗时钟、攻击状态机、事件队列、角色状态写入或全局随机数。Context 仅保存不可变 YAML 规则，get_rule 取出值后可销毁 Context，后续纯计算不需要 Context。C++20，yaml-cpp 只用于配置加载。

## 公共接口

| C API | 功能 |
| --- | --- |
| combat_create_context / combat_destroy_context | 配置 Context 生命周期 |
| combat_load_template / combat_get_rule | 加载、获取规则值 |
| combat_calculate_hit | 几何命中或外部命中结果与概率校验 |
| combat_calculate_damage | 攻击倍率、暴击，返回原始伤害 |
| combat_calculate_defense | 护甲、抗性与格挡，返回最终伤害 |
| combat_calculate_effect | 当前数值加 delta 并夹紧到 0..max_value |
| combat_query_targets | XZ 平面圆形/扇形候选筛选，输出 0/1 掩码 |
| combat_resolve_attack / combat_resolve_attacks | 单次/批量命中与伤害计算 |
| combat_get_attack_input_stride / combat_get_attack_result_stride | ABI 步长（字节） |

C++ 原生接口见 combat_calculator.hpp；C ABI 见 combat_api.h，数据结构共用，不暴露 STL、指针所有权或异常。调用方管理内存，输入输出缓冲区必须对齐、不重叠。计算函数不分配内存，可并发使用互不重叠的缓冲区和只读规则。Context 加载与读取须由调用方协调，不与写入并发。C ABI 使用固定宽度数值，当前不承诺跨版本二进制兼容。

## 数据及计算契约

YAML 字段与 CombatDefinition / Rule 逐级一致。规则必须声明 `stages` 和 `mitigation`。前者分别启用 hit、scale、critical，按固定次序执行。关闭命中时按命中处理，关闭倍率时用原始攻击力，关闭暴击时不触发暴击。Nautilus 的接触判定要求开启 hit。后者按列表顺序组合 armor、resistance、block，可省略任意项。空列表跳过减伤。阶段不可重复，C 接口未使用的尾项填零。旧调用方需按新版头文件重新编译并同步更新模板。严格拒绝未知/重复/缺失字段、非法值及多文档；模板 ID 最多 63 个 ASCII 标识字符。规则拷贝可按具体攻击覆盖，不共享可变状态。以下公式采用全部阶段和示例模板的减伤次序。

- 命中：GEOMETRY 模式要求 distance_m <= range_m 且绝对 angle_deg <= half_angle_deg；EXTERNAL 模式使用 external_hit（0/1），忽略几何字段。两种模式均要求 hit_roll < hit_probability。输入距离、角度由调用者或引擎提供。
- 原始伤害：attack × damage_multiplier × (暴击时 critical_multiplier，否则 1)。暴击条件 critical_roll < critical_rate。
- 护甲：attack_minus_defense 为 max(0, raw_damage - defense)；armor_ratio 为 raw_damage × armor_scale/(armor_scale+defense)。
- 最终伤害：护甲后伤害 × (1-resistance)，若该值大于零且 block_roll < block_rate，再乘 block_damage_multiplier。damage_reduction = raw_damage - final_damage。
- 数值效果：new_value = clamp(current_value+delta,0,max_value)，applied_delta 为实际变化，depleted 表示正值首次降至 0；不代表游戏死亡规则。
- 候选筛选：XZ 平面，圆形包含半径边界，扇形还检查夹角；原点视为命中。候选 ID 非零、坐标有限，保留顺序；不去重、不执行空间索引或阵营过滤。

所有攻击数值有限且非负，概率、抗性与格挡剩余倍率 0..1，随机采样 [0,1)，暴击倍率 >=1，armor_scale>0。调用者负责随机种子；外部已完成全部命中判定时设置 hit_probability=1。使用 double 中间计算并校验 float 溢出。综合未命中返回 hit=0 和零伤害；所有输入字段仍按适用规则校验。综合单次错误返回错误码并在可写结果中标明（空指针除外）；批量顶层错误不写出，单行错误只影响本行。批量结果不累加生命值，不自动处理同一目标多次受击或死亡顺序，由业务层负责。

## ABI 与接入

Rule 48 字节，AttackInput 48（hit 0、damage 20、defense 28），AttackResult 28（error 0、hit 4、critical 8、blocked 12、raw_damage 16、damage_reduction 20、final_damage 24），EffectInput/Result 均 12，TargetQuery 28、TargetCandidate 16。WASM 使用 DataView 小端读取；原生使用头文件的结构布局和 ABI 断言。

Three.js：独立 combat.wasm 只收发值，不与 equipment.wasm 交换指针。业务从 Character 快照提取有效攻击与防御，计算后通过 Character API 提交实际生命变化。装备直接影响 Character 有效属性，Combat 不知道装备来源。
Unreal：可由 GameplayEffectExecutionCalculation 或其他业务代码调用 C++/C ABI，GAS 负责属性写入、技能状态与时钟。Unity 可使用 P/Invoke，Godot 可使用 GDExtension。其他引擎未实际接入验证。

## 验收

原生独立测试（核心、YAML、C API、控制台）、WASM 单次和 100/1000/10000 行批量测试、综合浏览器（距离、铁剑/钢剑、头盔减伤、死亡）、Release 100/1000/10000/100000 次攻击批量基准。基准仅计算耗时，不代表战斗模拟帧率，不含查询候选、动画、AI、角色写入或跨语言开销。

v0.1 只实现上述默认规则；更复杂伤害类型、持续效果调度、空间索引、引擎专属插件等后续按需求扩展，不提前实现技能框架。
