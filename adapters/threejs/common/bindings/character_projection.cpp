#include "gamekit/character/character_api.h"
#include "gamekit/character/character_manager.hpp"
#include <cstddef>
using namespace gamekit::character;
// 示例专用的数值面板，JS 读取的偏移只在这里固定。
typedef struct character_attributes {
    float max_health, max_stamina, attack, defense, movement_speed_mps;
} character_attributes;

typedef struct demo_snapshot {
    character_id id;
    character_transform transform;
    character_attributes base_attributes;
    character_attributes effective_attributes;
    float health, stamina;
    uint32_t alive;
    character_error error; /* 无效 ID 时仅 id 和 error 有意义 */
} demo_snapshot;

static_assert(sizeof(demo_snapshot) == 80);
static_assert(offsetof(demo_snapshot, id) == 0);
static_assert(offsetof(demo_snapshot, transform) == 8);
static_assert(offsetof(demo_snapshot, base_attributes) == 24);
static_assert(offsetof(demo_snapshot, effective_attributes) == 44);
static_assert(offsetof(demo_snapshot, health) == 64);
static_assert(offsetof(demo_snapshot, stamina) == 68);
static_assert(offsetof(demo_snapshot, alive) == 72);
static_assert(offsetof(demo_snapshot, error) == 76);

static character_attributes attributes(const Attributes& a){
    return {a.at("max_health"),a.at("max_stamina"),a.at("attack"),a.at("defense"),a.at("movement_speed_mps")};
}
extern "C" {
uint32_t demo_character_get_snapshot_stride(){return sizeof(demo_snapshot);}
character_error demo_character_get_snapshots(character_context* c,const character_id* ids,uint32_t count,demo_snapshot* out){
    if(!c||(count&&(!ids||!out)))return CHARACTER_INVALID_ARGUMENT;
    try{
        auto snapshots=context_manager(c)->get_snapshots({ids,count});
        for (uint32_t i = 0; i < count; ++i) {
            const auto& result = snapshots[i];
            demo_snapshot row{};
            row.id = ids[i];
            row.error = result?CHARACTER_OK:CHARACTER_INVALID_ID;
            if (result) {
                const auto& s = result.value;
                row.transform = {s.transform.x,s.transform.y,s.transform.z,s.transform.yaw_rad};
                row.base_attributes = attributes(s.base_attributes);
                row.effective_attributes = attributes(s.effective_attributes);
                row.health = s.resources.at("health");
                row.stamina = s.resources.at("stamina");
                row.alive = s.alive ? 1u : 0u;
            }
            out[i] = row;
        }
        return static_cast<character_error>(CHARACTER_OK);
    }catch(...){return CHARACTER_INTERNAL_ERROR;}
}
character_error demo_character_apply_health_delta(character_context* c,character_id id,float d,uint32_t* died){
    return character_apply_resource_delta(c,id,"health",d,died);
}
character_error demo_character_apply_stamina_delta(character_context* c,character_id id,float d){
    return character_apply_resource_delta(c,id,"stamina",d,nullptr);
}
character_error demo_character_boost(character_context* c,character_id id,const char* source,float value){
    return character_set_modifier(c,id,source,"attack",CHARACTER_ADD,value);
}
}
