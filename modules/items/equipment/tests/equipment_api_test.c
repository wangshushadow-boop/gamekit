#include "gamekit/equipment/equipment_api.h"
#ifdef GAMEKIT_EQUIPMENT_YAML
#include "gamekit/equipment/equipment_yaml_api.h"
#endif
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

int main(int argc, char** argv) {
    gear_context* g = gear_create();
    CHECK(g);
#ifdef GAMEKIT_EQUIPMENT_YAML
    CHECK(argc == 3);
    CHECK(gear_load_layout(g, argv[1]) == GEAR_OK);
    CHECK(gear_load_template(g, argv[2], "weapon") == GEAR_OK);
#else
    (void)argc;
    (void)argv;
    const char* categories[] = {"weapon"};
    const gear_slot slot = {"main_hand", categories, 1};
    const gear_modifier bonus = {"attack", GEAR_ADD, 8};
    const gear_definition d = {"equipment.iron_sword", "iron_sword", "main_hand", &bonus, 1};
    CHECK(gear_configure(g, &slot, 1) == GEAR_OK);
    CHECK(gear_register_template(g, &d, "weapon") == GEAR_OK);
#endif
    CHECK(gear_attach(g, 9) == GEAR_OK);
    CHECK(gear_swap(g, 9, 0, 77, "iron_sword") == GEAR_SLOT_EMPTY);
    CHECK(gear_equip(g, 9, 0, 77, "iron_sword") == GEAR_OK);
    uint64_t item = 0;
    CHECK(gear_get(g, 9, 0, &item) == GEAR_OK && item == 77);
    CHECK(gear_equip(g, 9, 0, 78, "iron_sword") == GEAR_SLOT_OCCUPIED);
    CHECK(gear_swap(g, 9, 0, 78, "iron_sword") == GEAR_OK);
    CHECK(gear_get(g, 9, 0, &item) == GEAR_OK && item == 78);
    CHECK(gear_detach(g, 9) == GEAR_NOT_EMPTY);
    CHECK(gear_unequip(g, 9, 0) == GEAR_OK && gear_detach(g, 9) == GEAR_OK);
    gear_destroy(g);
    return 0;
}
