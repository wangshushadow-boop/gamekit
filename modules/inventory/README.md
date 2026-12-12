# 背包模块 / Inventory

v0.1：物品定义、堆叠、拆分、合并、容量、重量、跨容器转移；不依赖角色或装备。

用 `capture()` 保存容器和物品，再在注册了相同模板的空管理器中调用 `restore(snapshot, &error)`。`get_snapshot(id)` 只用于查询。恢复成功返回 `true`，错误码指针可省略。

- [设计与接口](docs/design.md)
- [C API](include/gamekit/inventory/inventory_api.h)
- [铁剑](templates/example.yaml) / [面包](templates/bread.yaml)

在仓库根目录运行：

```bash
./scripts/build.sh native
./build/dev/modules/inventory/inventory_demo modules/inventory/templates
./scripts/build.sh web
./scripts/run_web.sh
```

打开 http://localhost:8080/inventory.html 进行网页验证。管理器可整体恢复容器、实例、格位与编号序列。存储介质和跨模块事务由宿主选择。见[独立接入](../../examples/standalone/README.md)。
