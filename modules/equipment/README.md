# 装备模块 / Equipment

按[槽位配置](templates/slots.yaml)管理占用、类别限制与修正描述。独立核心不引用其他玩法模块。

- [设计](docs/design.md)
- [C API](include/gamekit/equipment/equipment_api.h)
- [铁剑](templates/example.yaml) / [钢剑](templates/steel_sword.yaml) / [铁盔](templates/iron_helmet.yaml)

按[独立工程](../../examples/standalone/README.md)构建。使用根工程时运行以下示例。

```sh
./build/dev/modules/equipment/equipment_demo modules/equipment/templates/slots.yaml modules/equipment/templates/example.yaml
```

角色与背包联动见[换装事务](../../composition/README.md)。
