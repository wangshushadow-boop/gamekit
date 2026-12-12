#include "gamekit/equipment/equipment_api.h"
#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/equipment/template_loader.hpp"
#include <memory>
using namespace gamekit::equipment;
struct gear_context{EquipmentManager gear;};
template<class F> static int32_t guard(gear_context* c,F fn){
    if(!c)return GEAR_INVALID_ARGUMENT;
    try{return static_cast<int32_t>(fn(c->gear));}catch(...){return GEAR_INTERNAL_ERROR;}
}
extern "C" {
gear_context* gear_create(const char* path){
    if(!path)return nullptr;
    try{
        auto layout=load_layout(std::filesystem::u8path(path));
        auto c=std::make_unique<gear_context>();
        if(!layout||c->gear.configure(std::move(layout.value))!=EquipmentError::none)return nullptr;
        return c.release();
    }catch(...){return nullptr;}
}
void gear_destroy(gear_context* c){delete c;}
int32_t gear_load(gear_context* c,const char* path,const char* category){
    if(!path||!category)return GEAR_INVALID_ARGUMENT;
    return guard(c,[&](auto& g){
        auto d=load_template(std::filesystem::u8path(path));
        return d?g.register_template(std::move(d.value),category):d.error;
    });
}
int32_t gear_attach(gear_context* c,uint64_t owner){return guard(c,[&](auto& g){return g.attach(owner);});}
int32_t gear_detach(gear_context* c,uint64_t owner){return guard(c,[&](auto& g){return g.detach(owner);});}
int32_t gear_change(gear_context* c,uint64_t owner,uint32_t slot,uint64_t item,const char* key,uint32_t occupied){
    if(occupied>1||(!key&&item))return GEAR_INVALID_ARGUMENT;
    return guard(c,[&](auto& g){return g.change(owner,slot,{item,key?key:""},occupied!=0);});
}
int32_t gear_get(const gear_context* c,uint64_t owner,uint32_t slot,uint64_t* item){
    if(!c||!item)return GEAR_INVALID_ARGUMENT;
    auto row=c->gear.get_loadout(owner);
    if(!row)return GEAR_NOT_ATTACHED;
    if(slot>=row->size())return GEAR_INVALID_ARGUMENT;
    *item=(*row)[slot].item;
    return GEAR_OK;
}
}
