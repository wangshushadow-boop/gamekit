# AI v0.1 — 独立算法库

与 Combat 一致，纯 C++20，独立于 Character、Combat、引擎和游戏时间。配置 Context 只保存规则；计算接口可脱离 Context 使用。不注册角色、不运行行为树/FSM、不执行移动、攻击或导航，不持有 NPC 状态。业务或引擎提供已采集的候选数据、距离/夹角及可见/可达/存活/敌对标记；允许平面、三维和球面世界。外部空间索引、遮挡检测及阵营规则由业务决定。

| 接口 | 职责 |
| --- | --- |
| ai_create_context / destroy_context | 配置生命周期 |
| ai_load_template / ai_get_rule / ai_get_behaviors | 加载模板、复制感知规则、借用只读行为表 |
| ai_calculate_perception | 距离、半角及位标记筛选，输出掩码 |
| ai_select_target | 按距离、威胁和优先级评分选目标 |
| ai_choose_action | 启用候选行为的评分排序，支持自定义行为 ID |
| ai_calculate_steering | 对外部提供的方向归一化并乘速度，支持反向 |
| ai_calculate_formation | 局部矩形阵型偏移，末排居中 |
| ai_decide / ai_decide_batch | 按外部行为表和宿主标记进行单项或批量决策 |

## 契约

Rule 32 字节、Behavior 20、Candidate 32、TargetResult 16、ActionOption 16、DecisionInput 16、Intent 24、Vec3 12、SteeringInput 20、FormationInput 12。C ABI 固定宽度数值与调用方缓冲区；不跨边界抛异常。输入输出必须对齐且不重叠；规则不可在并发计算时被修改；配置加载须串行。算法不分配内存；不同批次可并行，但本版不自行创建线程。v0.1 不承诺跨版本 ABI 稳定。

感知使用 distance<=radius 与 angle<=half_angle，满足所有 required_flags 且无 excluded_flags。radius>0，角度 0..180，权重非负，威胁/优先级 0..1，标记 visible=1/reachable=2/alive=4/hostile=8。候选 ID 非零，由业务确保不含自身及无重复 ID。所有数值有限；保留字段为 0。`targeting` 可选 nearest、highest_threat 和 weighted。前两者分别按距离升序和威胁降序比较。加权得分为 (距离权重×(1-distance/radius)+威胁权重×threat+优先级权重×priority)/权重总和；全零权重分数为 0。同分选较小 ID；无目标返回 id=0,index=UINT32_MAX。行为评分可为负，同分选较小行为 ID，无启用项返回 ID 0。

模板版本为 2。仅选敌时可省略 `behaviors`。行为表支持任意数量的非零业务编号。每项按必需标记、排除标记和目标条件过滤。目标条件为 `any`、`none`、`present`、`near` 或 `far`，距离等于 `near_range_m` 视为近。宿主按自己的规则生成标记，无目标时仍可执行符合条件的行为。评分取最大值，同分取最小编号，无匹配返回 0。`Intent::score` 是目标分。独立的 `score_behavior` 接受任意数量的观测值和有符号权重。

C++ 传入只读行为切片。C 接口 `ai_get_behaviors` 返回模板上下文持有的指针和数量，销毁上下文前结束借用。批量共享规则、行为表与候选数组，各行指定候选偏移和数量。共享参数非法时不写入，单行数据错误只影响该行。

## Nautilus 接入

C++ 游戏核心直接链接 AI：兔子选择成熟果丛、感知可跟随玩家并按业务优先级选行为；人形 NPC 和壳角兽共用 enemy.yaml 的感知与选敌策略。人形 NPC 使用观测项和战术权重评价攻击能力。壳角兽在游戏层按警戒距离和视线追击玩家，并执行冲撞、收招和归巢。球面距离及切向计算保留在 Nautilus，动物行为参数位于游戏 YAML。游戏 C ABI 与存档保持不变。独立 ai.wasm 同时支持其他 Web 业务。其他引擎可直接调用同样的 C/C++ 算法接口。

## 验收

核心、YAML、C API、控制台 Demo；WASM 100/1000/10000 行；Nautilus 原生与浏览器回归。Release 基准 100/1000/2000/10000 NPC，每个 16 个已生成候选，30 次采样，分别记录感知、选敌、完整批量决策 p50/p95/p99。候选生成、真实视线、寻路、动画、引擎和跨语言开销不计入原生基准，不等于游戏帧率。后续按测量结果增加空间索引、群体协调/避让或复杂战术；不提前开发完整引擎 AI。
