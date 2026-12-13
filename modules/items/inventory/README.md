# Inventory 背包

Inventory 管理物品定义、实例、容器和归属。玩家背包、仓库、商店库存和装备存储使用相同的库存规则。宿主决定访问权限、配方、定价与装备条件。

| CMake 目标 | 接入方式 |
| --- | --- |
| `gamekit::inventory` | C++20 核心，只依赖标准库。[统一入口](include/gamekit/inventory/inventory.hpp) |
| `gamekit::inventory_yaml` | 开启 `GAMEKIT_INVENTORY_YAML` 后使用 [YAML 模板加载器](include/gamekit/inventory/template_loader.hpp)，需要 yaml-cpp 0.7+ |
| `gamekit::inventory_api` | [原生 C 接口](include/gamekit/inventory/inventory_api.h)，可用 `GAMEKIT_INVENTORY_API=OFF` 关闭 |

独立构建默认关闭 YAML，根工程为 Nautilus 开启 YAML。C 调用方可直接使用 `inventory_register_template` 注册定义。启用 YAML 后也可通过 [C 模板接口](include/gamekit/inventory/inventory_yaml_api.h) 读取文件。

## 使用示例

```cpp
#include "gamekit/inventory/inventory.hpp"

bool deposit() {
    using namespace gamekit::inventory;
    InventoryManager inventory;
    if (inventory.register_template({1, "bread", "面包", "food", 20, 200}) != InventoryError::none)
        return false;
    const auto bag = inventory.create(8, 20000);
    const auto store = inventory.create(16, 50000);
    if (!bag || !store || inventory.add(bag.value, "bread", 25) != InventoryError::none)
        return false;
    return inventory.transfer(bag.value, store.value, "bread", 5) == InventoryError::none;
}
```

`get_snapshot` 返回单个容器副本。`capture` 保存完整库存状态。先在空管理器注册相同的物品定义，再调用 `restore(state, &error)` 恢复。恢复失败时管理器保持原状。

## 分批交付

C++ 宿主为每笔锁货分配一个非零的 `ReservationId`，在同一个管理器内永久唯一。可以使用随存档持久化的递增序号。假设背包里有 25 个面包，调用 `reserve(42, bag, "bread", 22)` 成功后仍持有 25 个，可用 3 个。再调用 `deliver(42, store, 5, 22)` 向仓库交付 5 个，最后一个参数是本次交付前的锁定余量。成功后 `reservation(42).value.remaining` 为 17。调用 `release(42)` 解锁余下的 17 个，背包的 20 个面包全部可用。

每步先检查返回值是否为 `InventoryError::none`。重试同一笔交付时保留原来的余量参数。重复锁货、过期的余量和重复撤单均返回 `invalid_argument`，库存保持不变。

## 独立接入

```sh
cmake -S tests/standalone -B build/isolated/inventory -DMODULE=inventory
cmake --build build/isolated/inventory
ctest --test-dir build/isolated/inventory --output-on-failure
```

`inventory_demo` 默认使用内置定义。开启 YAML 后可传入 `modules/items/inventory/templates` 目录。`inventory_benchmark` 作为独立目标运行。

[设计约束](docs/design.md) · [控制台示例](demo/main.cpp) · [测试与基准](tests/) · [物品模板](templates/bread.yaml)
