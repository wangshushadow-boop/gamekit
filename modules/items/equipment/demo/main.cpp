#include "gamekit/equipment/equipment.hpp"
#ifdef GAMEKIT_EQUIPMENT_YAML
#include "gamekit/equipment/template_loader.hpp"
#endif
#include <iostream>
#include <utility>

using namespace gamekit::equipment;

int main(int argc, char** argv) {
    Layout layout{{"main_hand", {"weapon"}}};
    EquipmentDefinition definition{1, "equipment.iron_sword", "iron_sword", "main_hand",
                                   {{"attack", ModifierOperation::add, 8}}};
#ifdef GAMEKIT_EQUIPMENT_YAML
    if (argc != 1 && argc != 3) return 1;
    if (argc == 3) {
        auto slots = load_layout(argv[1]);
        auto gear = load_template(argv[2]);
        if (!slots || !gear) return 1;
        layout = std::move(slots.value);
        definition = std::move(gear.value);
    }
#else
    (void)argv;
    if (argc != 1) return 1;
#endif
    EquipmentManager manager;
    using E = EquipmentError;
    if (manager.apply_config(std::move(layout)) != E::none ||
        manager.register_template(definition, "weapon") != E::none ||
        manager.attach(1) != E::none ||
        manager.change(1, 0, Operation::equip, {42, definition.item_definition_id}) != E::none) return 1;
    std::cout << definition.slot << " = " << manager.get_loadout(1).front().item_definition_id << '\n';
}
