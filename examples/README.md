# 多模块组合示例

[Nautilus · 螺屿](nautilus/README.md) 是可玩的第三人称小星球示例。游戏会话在组合层管理，通过 Character、Inventory、Equipment 的公开接口管理角色、物品和装备，通过独立 Combat 接口计算战斗数值；业务层负责固定步长、球面移动和具体玩法。
单模块示例位于各模块的 `demo/`。
