#include "gamekit/composition/loadout_api.h"
#include "gamekit/composition/loadouts.hpp"
#include "gamekit/equipment/template_loader.hpp"
#include <cstddef>
#include <filesystem>
#include <memory>
#include <utility>
using namespace gamekit::composition;
using gamekit::equipment::load_template;
struct equipment_context {
    Loadouts manager;
    equipment_context(gamekit::character::CharacterManager& c,gamekit::inventory::InventoryManager& i):manager(c,i){}
};
static_assert(sizeof(equipment_loadout)==72);
static_assert(offsetof(equipment_loadout,items)==16);
static_assert(static_cast<int>(EquipmentError::internal_error)==EQUIPMENT_INTERNAL_ERROR);
namespace {
equipment_error code(EquipmentError e){return static_cast<equipment_error>(e);}
template<class F> equipment_error guard(F&& f){try{return f();}catch(...){return EQUIPMENT_INTERNAL_ERROR;}}
}
extern "C" {
equipment_context* equipment_create_context(character_context* c,inventory_context* i){
    auto* characters=gamekit::character::context_manager(c);
    auto* inventories=gamekit::inventory::context_manager(i);
    if(!characters||!inventories)return nullptr;
    try {
        auto context = std::make_unique<equipment_context>(*characters, *inventories);
        // 示例 C 面板保留固定的七槽数据布局。
        if (context->manager.apply_config(gamekit::equipment::Layout{{"main_hand", {"weapon", "tool"}}, {"off_hand", {"weapon", "armor"}},
                {"head", {"armor"}}, {"chest", {"armor"}}, {"legs", {"armor"}}, {"feet", {"armor"}},
                {"ring", {"accessory"}}}) != gamekit::composition::EquipmentError::none) return nullptr;
        return context.release();
    } catch (...) { return nullptr; }
}
equipment_error equipment_destroy_context(equipment_context* c){
    if(!c)return EQUIPMENT_OK;
    if(!c->manager.empty())return EQUIPMENT_NOT_EMPTY;
    delete c;return EQUIPMENT_OK;
}
equipment_error equipment_load_template(equipment_context* c,const char* path){
    if(!c||!path||!*path)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]{auto r=load_template(std::filesystem::u8path(path));return r?code(c->manager.register_template(std::move(r.value))):static_cast<equipment_error>(r.error);});
}
equipment_error equipment_attach(equipment_context* c,character_id id,inventory_id bag){
    if(!c)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.attach(id,bag));});
}
equipment_error equipment_detach(equipment_context* c,character_id id){
    if(!c)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.detach(id));});
}
equipment_error equipment_equip(equipment_context* c,character_id id,uint32_t slot,inventory_item_id item){
    if(!c||slot>=EQUIPMENT_SLOT_COUNT)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.equip(id,slot,item));});
}
equipment_error equipment_unequip(equipment_context* c,character_id id,uint32_t slot){
    if(!c||slot>=EQUIPMENT_SLOT_COUNT)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.unequip(id,slot));});
}
equipment_error equipment_swap(equipment_context* c,character_id id,uint32_t slot,inventory_item_id item){
    if(!c||slot>=EQUIPMENT_SLOT_COUNT)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.swap(id,slot,item));});
}
uint32_t equipment_get_loadout_stride(void){return sizeof(equipment_loadout);}
equipment_error equipment_get_loadout(const equipment_context* c,character_id id,equipment_loadout* out){
    if(!c||!out)return EQUIPMENT_INVALID_ARGUMENT;
    return guard([&]()->equipment_error{
        auto r=c->manager.get_loadout(id);if(!r)return code(r.error);
        equipment_loadout row{};row.character_id=r.value.character_id;row.inventory_id=r.value.inventory_id;
        if(r.value.slots.size()!=EQUIPMENT_SLOT_COUNT)return EQUIPMENT_INTERNAL_ERROR;
        for(size_t i=0;i<r.value.slots.size();++i)row.items[i]=r.value.slots[i].item;
        *out=row;return EQUIPMENT_OK;
    });
}
}
