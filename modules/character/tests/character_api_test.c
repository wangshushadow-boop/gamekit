#include "gamekit/character/character_api.h"
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); exit(1); } } while (0)

int main(int argc, char** argv) {
    CHECK(argc == 2);
    character_context* a = character_create_context();
    character_context* b = character_create_context();
    CHECK(a && b);
    CHECK(character_get_snapshot_stride() == sizeof(character_snapshot));
    CHECK(sizeof(character_snapshot) == 80);
    CHECK(offsetof(character_snapshot, effective_attributes) == 44);
    CHECK(character_load_template(a, argv[1]) == CHARACTER_OK);
    CHECK(character_load_template(a, argv[1]) == CHARACTER_DUPLICATE_TEMPLATE);
    character_id ids[3] = {0};
    CHECK(character_create_batch(a, "infantry_basic", 2, ids) == CHARACTER_OK);
    CHECK(character_create(a, "infantry_basic", "blue", 1,2,3,0, &ids[2]) == CHARACTER_OK);
    CHECK(character_get_count(a) == 3 && character_get_count(b) == 0);
    CHECK(character_create_batch(b, "infantry_basic", 1, ids) == CHARACTER_UNKNOWN_TEMPLATE);
    CHECK(character_create_batch(a, "missing", 1, ids) == CHARACTER_UNKNOWN_TEMPLATE);
    CHECK(character_get_count(a) == 3 && ids[0] == 1);
    CHECK(character_set_modifier(a, ids[0], "sword", CHARACTER_ATTACK, CHARACTER_ADD, 8) == CHARACTER_OK);
    uint32_t died = 99;
    CHECK(character_apply_health_delta(a, ids[0], -25, &died) == CHARACTER_OK && died == 0);
    CHECK(character_apply_stamina_delta(a, ids[0], -10) == CHARACTER_OK);
    CHECK(character_set_transform(a, ids[0], 8, 0, 9, 0.5f) == CHARACTER_OK);
    character_snapshot rows[3];
    CHECK(character_get_snapshots(a, ids, 3, rows) == CHARACTER_OK);
    CHECK(rows[0].id == ids[0] && rows[0].error == CHARACTER_OK);
    CHECK(rows[0].health == 75 && rows[0].stamina == 90 && rows[0].alive == 1);
    CHECK(rows[0].base_attributes.attack == 12 && rows[0].effective_attributes.attack == 20);
    CHECK(rows[0].transform.x == 8 && rows[0].transform.z == 9 && rows[0].transform.yaw_rad == 0.5f);
    CHECK(character_remove_modifiers(a, ids[0], "sword") == CHARACTER_OK);
    CHECK(character_apply_health_delta(a, ids[0], -1000, &died) == CHARACTER_OK && died == 1);
    CHECK(character_apply_health_delta(a, ids[0], 1, NULL) == CHARACTER_INVALID_STATE);
    CHECK(character_destroy(a, ids[1]) == CHARACTER_OK);
    CHECK(character_get_snapshots(a, ids, 3, rows) == CHARACTER_OK);
    CHECK(rows[0].alive == 0 && rows[0].health == 0 && rows[0].effective_attributes.attack == 12);
    CHECK(rows[1].id == ids[1] && rows[1].error == CHARACTER_INVALID_ID);
    CHECK(rows[2].id == ids[2] && rows[2].error == CHARACTER_OK);
    CHECK(character_get_snapshots(a, NULL, 0, NULL) == CHARACTER_OK);
    CHECK(character_get_snapshots(NULL, ids, 3, rows) == CHARACTER_INVALID_ARGUMENT);
    CHECK(character_set_modifier(a, ids[0], "sword", 100, CHARACTER_ADD, 1) == CHARACTER_INVALID_ARGUMENT);
    character_destroy_context(a);
    character_destroy_context(b);
    puts("C ABI test passed");
    return 0;
}
