# 装备模块 / Equipment

v0.1：槽位、穿戴、卸下、换装和角色属性修正。依赖已有 Character 与 Inventory 的公开接口。

- [设计](docs/design.md)
- [C API](include/gamekit/equipment/equipment_api.h)
- [铁剑](templates/example.yaml) / [钢剑](templates/steel_sword.yaml) / [铁盔](templates/iron_helmet.yaml)

仓库根目录执行：

```bash
./scripts/build.sh all
./scripts/run_web.sh
```

浏览器打开 http://localhost:8080/equipment.html 。

控制台演示：

```bash
./build/dev/modules/equipment/equipment_demo modules/character/templates/example.yaml modules/inventory/templates/example.yaml modules/equipment/templates/example.yaml
```

预期攻击 12 → 20 → 12，背包物品数量 1 → 0 → 1。实际验收以 CI 与本地测试为准。
