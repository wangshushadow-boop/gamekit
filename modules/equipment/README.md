# 装备模块 / Equipment

按[槽位配置](templates/slots.yaml)管理占用、类别限制与修正描述。独立核心不引用其他玩法模块。

用 `capture()` 保存占用关系，再在配置了相同布局和模板的空管理器中调用 `restore(snapshot, &error)`。恢复成功返回 `true`，错误码指针可省略。

- [设计](docs/design.md)
- [C API](include/gamekit/equipment/equipment_api.h)
- [铁剑](templates/example.yaml) / [钢剑](templates/steel_sword.yaml) / [铁盔](templates/iron_helmet.yaml)

按[独立工程](../../examples/standalone/README.md)构建。使用根工程时运行以下示例。

```sh
./build/dev/modules/equipment/equipment_demo modules/equipment/templates/slots.yaml modules/equipment/templates/example.yaml
```

角色与背包联动见[换装事务](../../composition/README.md)。
