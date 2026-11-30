# 背包模块 / Inventory

v0.1：物品定义、堆叠、拆分、合并、容量、重量、跨容器转移；不依赖角色或装备。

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

打开 http://localhost:8080/inventory.html 进行网页验证。原生测试、WASM 及浏览器验证已通过 [CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46402996810)。尚不支持持久化；装备联动通过组合层的公开操作实现。
