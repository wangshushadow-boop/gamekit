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
    CHECK(sizeof(character_snapshot) == 40);
    CHECK(offsetof(character_snapshot, level) == 24);
    CHECK(character_load_template(a, argv[1]) == CHARACTER_OK);
    CHECK(character_load_template(a, argv[1]) == CHARACTER_DUPLICATE_TEMPLATE);
    character_id ids[3] = {0};
    CHECK(character_create_batch(a, "infantry_basic", 2, ids) == CHARACTER_OK);
    CHECK(character_create(a, "infantry_basic", "blue", 1,2,3,0, &ids[2]) == CHARACTER_OK);
    CHECK(character_get_count(a) == 3 && character_get_count(b) == 0);
    CHECK(character_create_batch(b, "infantry_basic", 1, ids) == CHARACTER_UNKNOWN_TEMPLATE);
    CHECK(character_create_batch(a, "missing", 1, ids) == CHARACTER_UNKNOWN_TEMPLATE);
    CHECK(character_get_count(a) == 3 && ids[0] == 1);
    CHECK(character_set_modifier(a, ids[0], "sword", "attack", CHARACTER_ADD, 8) == CHARACTER_OK);
    uint32_t died = 99;
    CHECK(character_apply_resource_delta(a, ids[0],"health", -25, &died) == CHARACTER_OK && died == 0);
    CHECK(character_apply_resource_delta(a, ids[0],"stamina",-10,NULL) == CHARACTER_OK);
    CHECK(character_set_transform(a, ids[0], 8, 0, 9, 0.5f) == CHARACTER_OK);
    float value;
    character_snapshot rows[3];
    CHECK(character_get_snapshots(a, ids, 3, rows) == CHARACTER_OK);
    CHECK(rows[0].id == ids[0] && rows[0].error == CHARACTER_OK);
    CHECK(character_get_value(a,ids[0],CHARACTER_RESOURCE,"health",&value)==CHARACTER_OK && value == 75 && character_get_value(a,ids[0],CHARACTER_RESOURCE,"stamina",&value)==CHARACTER_OK && value == 90 && rows[0].alive == 1);
    CHECK(character_get_value(a,ids[0],CHARACTER_BASE,"attack",&value)==CHARACTER_OK && value == 12 && character_get_value(a,ids[0],CHARACTER_EFFECTIVE,"attack",&value)==CHARACTER_OK && value == 20);
    CHECK(rows[0].transform.x == 8 && rows[0].transform.z == 9 && rows[0].transform.yaw_rad == 0.5f);
    CHECK(character_remove_modifiers(a, ids[0], "sword") == CHARACTER_OK);
    CHECK(character_apply_resource_delta(a, ids[0],"health", -1000, &died) == CHARACTER_OK && died == 1);
    CHECK(character_apply_resource_delta(a, ids[0],"health", 1, NULL) == CHARACTER_INVALID_STATE);
    CHECK(character_destroy(a, ids[1]) == CHARACTER_OK);
    CHECK(character_get_snapshots(a, ids, 3, rows) == CHARACTER_OK);
    CHECK(rows[0].alive == 0 && character_get_value(a,ids[0],CHARACTER_RESOURCE,"health",&value)==CHARACTER_OK && value == 0 && character_get_value(a,ids[0],CHARACTER_EFFECTIVE,"attack",&value)==CHARACTER_OK && value == 12);
    CHECK(rows[1].id == ids[1] && rows[1].error == CHARACTER_INVALID_ID);
    CHECK(rows[2].id == ids[2] && rows[2].error == CHARACTER_OK);
    CHECK(character_get_snapshots(a, NULL, 0, NULL) == CHARACTER_OK);
    CHECK(character_get_snapshots(NULL, ids, 3, rows) == CHARACTER_INVALID_ARGUMENT);
    CHECK(character_set_modifier(a, ids[0], "sword", "other", CHARACTER_ADD, 1) == CHARACTER_INVALID_ARGUMENT);
    character_destroy_context(a);
    character_destroy_context(b);
    puts("C ABI test passed");
    return 0;
}
