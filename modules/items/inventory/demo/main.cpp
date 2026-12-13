#include "gamekit/inventory/inventory.hpp"
#ifdef GAMEKIT_INVENTORY_YAML
#include "gamekit/inventory/template_loader.hpp"
#endif
#include <iostream>

using namespace gamekit::inventory;

int main(int argc, char** argv) {
    InventoryManager manager;
    ItemDefinition bread{1, "bread", "面包", "food", 20, 200};
#ifdef GAMEKIT_INVENTORY_YAML
    if (argc > 2) return 1;
    if (argc == 2) {
        std::string error;
        auto loaded = load_template(std::filesystem::path(argv[1]) / "bread.yaml", &error);
        if (!loaded) {
            std::cerr << error << '\n';
            return 1;
        }
        bread = std::move(loaded.value);
    }
#else
    (void)argv;
    if (argc != 1) return 1;
#endif
    if (manager.register_template(std::move(bread)) != InventoryError::none) return 1;
    auto bag = manager.create(8, 20000);
    auto store = manager.create(8, 20000);
    if (!bag || !store || manager.add(bag.value, "bread", 25) != InventoryError::none) return 1;
    if (manager.transfer(bag.value, store.value, "bread", 5) != InventoryError::none) return 1;
    for (auto id : {bag.value, store.value}) {
        const auto state = manager.get_snapshot(id);
        if (!state) return 1;
        std::cout << "容器 " << id << " 重量 " << state.value.weight_g << " g\n";
        for (const auto& item : state.value.items)
            std::cout << item.definition_id << " x " << item.quantity << '\n';
    }
}
