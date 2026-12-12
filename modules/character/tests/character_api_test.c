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
    CHECK(offsetof(character_snapshot, level) == 8);
    CHECK(character_load_template(a, argv[1]) == CHARACTER_OK);
    CHECK(character_load_template(a, argv[1]) == CHARACTER_DUPLICATE_TEMPLATE);
    const character_id ids[3]={11,42,77};
    CHECK(character_create_batch(a,ids,2,"infantry_basic",NULL)==CHARACTER_OK);
    CHECK(character_create(a,ids[2],"infantry_basic","blue")==CHARACTER_OK);
    CHECK(character_create(a,ids[0],"infantry_basic",NULL)==CHARACTER_DUPLICATE_ID);
    CHECK(character_create(a,0,"infantry_basic",NULL)==CHARACTER_INVALID_ID);
    CHECK(character_get_count(a)==3&&character_get_count(b)==0);
    CHECK(character_create_batch(b,ids,1,"infantry_basic",NULL)==CHARACTER_UNKNOWN_TEMPLATE);
    CHECK(character_create_batch(a,ids,1,"missing",NULL)==CHARACTER_UNKNOWN_TEMPLATE);
    CHECK(character_create_batch(a,NULL,1,"infantry_basic",NULL)==CHARACTER_INVALID_ARGUMENT);
    CHECK(character_create_batch(a,NULL,0,"infantry_basic",NULL)==CHARACTER_OK);
    CHECK(character_get_count(a)==3);
    CHECK(character_set_modifier(a, ids[0], "sword", "attack", CHARACTER_ADD, 8) == CHARACTER_OK);
    uint32_t died = 99;
    CHECK(character_apply_resource_delta(a, ids[0],"health", -25, &died) == CHARACTER_OK && died == 0);
    CHECK(character_apply_resource_delta(a, ids[0],"stamina",-10,NULL) == CHARACTER_OK);
    float value;
    character_snapshot rows[3];
    CHECK(character_get_snapshots(a, ids, 3, rows) == CHARACTER_OK);
    CHECK(rows[0].id == ids[0] && rows[0].error == CHARACTER_OK);
    CHECK(character_get_value(a,ids[0],CHARACTER_RESOURCE,"health",&value)==CHARACTER_OK && value == 75 && character_get_value(a,ids[0],CHARACTER_RESOURCE,"stamina",&value)==CHARACTER_OK && value == 90 && rows[0].alive == 1);
    CHECK(character_get_value(a,ids[0],CHARACTER_BASE,"attack",&value)==CHARACTER_OK && value == 12 && character_get_value(a,ids[0],CHARACTER_EFFECTIVE,"attack",&value)==CHARACTER_OK && value == 20);
    CHECK(rows[0].level==1&&rows[2].id==77);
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
