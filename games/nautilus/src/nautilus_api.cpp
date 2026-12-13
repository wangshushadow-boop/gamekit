#include "nautilus/game_host.hpp"
#include "nautilus/rules/action_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <new>
struct nautilus_context {
    std::filesystem::path root;
    std::string tuning_error;
    std::string save_bytes;
    std::string actor_simulation_bytes;
    std::unique_ptr<nautilus::GameHost> host;
    gamekit::spatial::SpatialQuery spatial{};
    gamekit_surface_motion surface_motion=nullptr;
    gamekit_vertical_motion vertical_motion=nullptr;
    void* motion_user=nullptr;
    nautilus_pose_sampler pose_sampler=nullptr;
    void* pose_user=nullptr;
    nautilus::SurfaceScene* active() noexcept{return &host->local_surface();}
    const nautilus::SurfaceScene* active()const noexcept{return &host->local_surface();}
};
static_assert(sizeof(gamekit_surface_motion_request)==80 && offsetof(gamekit_surface_motion_request,distance_m)==48 &&
    offsetof(gamekit_surface_motion_request,avoid)==72 && offsetof(gamekit_surface_motion_request,slide)==76);
static_assert(sizeof(gamekit_surface_motion_result)==56 && offsetof(gamekit_surface_motion_result,blocked)==48);
static_assert(sizeof(nautilus_actor)==80 && offsetof(nautilus_actor,id)==48 && offsetof(nautilus_actor,kind)==68);
static_assert(sizeof(nautilus_snapshot)==128 && offsetof(nautilus_snapshot,dodge_phase)==120);
static_assert(sizeof(nautilus_shop_state)==80);
static_assert(sizeof(nautilus_resource)==48 && sizeof(nautilus_building)==64 && sizeof(nautilus_home_state)==40);
static_assert(sizeof(nautilus_build_option)==80 && sizeof(nautilus_facility_state)==80);
static_assert(sizeof(nautilus_home_process)==152 && offsetof(nautilus_home_process,input_name)==24);
static_assert(sizeof(nautilus_planet_state)==36 && sizeof(nautilus_terrain_sample)==8);
static_assert(sizeof(nautilus_planet_record)==56 && sizeof(nautilus_universe_state)==40 && sizeof(nautilus_weather_state)==48);
static_assert(sizeof(nautilus_bush)==40 && sizeof(nautilus_event)==16);
static_assert(sizeof(nautilus_player_attributes)==32);
static_assert(sizeof(nautilus_player_inventory_state)==40 && offsetof(nautilus_player_inventory_state,bag_slots)==24);
static_assert(sizeof(nautilus_player_item)==192 && offsetof(nautilus_player_item,definition_id)==16 && offsetof(nautilus_player_item,category)==144 && offsetof(nautilus_player_item,target_slot)==176);
namespace {
template<class F> nautilus_error guard(F&& f){try{return f();}catch(...){return NAUTILUS_INTERNAL_ERROR;}}
// 旧输入命令显示游戏消息，直接交互接口返回可由两端一致处理的错误码。
nautilus_error construction_result(uint32_t message){
    switch(message){
        case NAUTILUS_CRAFTED: case NAUTILUS_PLACED: case NAUTILUS_REMOVED:return NAUTILUS_OK;
        case NAUTILUS_BAG_FULL: case NAUTILUS_BUILDING_LIMIT:return NAUTILUS_NO_SPACE;
        case NAUTILUS_SHOP_FAR: case NAUTILUS_NO_BUILDING:return NAUTILUS_OUT_OF_REACH;
        case NAUTILUS_NEED_MATERIALS:return NAUTILUS_NO_MATERIALS;
        case NAUTILUS_PLACE_BLOCKED:return NAUTILUS_INVALID_PLACEMENT;
        case NAUTILUS_FACILITY_OCCUPIED:return NAUTILUS_FACILITY_BUSY;
        default:return NAUTILUS_DENIED;
    }
}

}
static_assert(sizeof(nautilus_scenery)==40 && offsetof(nautilus_scenery,radius_m)==24);
static_assert(sizeof(nautilus_gear_info)==352 && offsetof(nautilus_gear_info,definition_id)==20 && offsetof(nautilus_gear_info,blade)==276);
static_assert(sizeof(nautilus_instance_quickbar)==64 && offsetof(nautilus_instance_quickbar,phase)==48);
static_assert(sizeof(nautilus_actor_combat_frame)==448 && offsetof(nautilus_actor_combat_frame,stance)==112 && offsetof(nautilus_actor_combat_frame,animation)==160 && offsetof(nautilus_actor_combat_frame,pose_phase)==216);
static_assert(sizeof(nautilus_pose_sample_request)==160 && offsetof(nautilus_pose_sample_request,animation)==88 && sizeof(nautilus_socket_frame)==96);
extern "C" {
nautilus_error nautilus_get_hurt_bodies(const nautilus_context* c,nautilus_hurt_body* out,uint32_t capacity){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    if(capacity<c->active()->actor_count())return NAUTILUS_BUFFER_TOO_SMALL;
    c->active()->read_hurt_bodies({out,c->active()->actor_count()});return NAUTILUS_OK;
}
nautilus_error nautilus_get_combat_actors(const nautilus_context* c,nautilus_actor_combat_frame* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    *written=c->active()->combat_actor_count();
    if(!out)return NAUTILUS_OK;
    if(capacity<*written)return NAUTILUS_BUFFER_TOO_SMALL;
    c->active()->read_combat_actors({out,*written});return NAUTILUS_OK;
}
nautilus_error nautilus_set_aim_ray(nautilus_context* c,nautilus_vec3 origin,nautilus_vec3 direction){
    const auto finite=[](nautilus_vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
    if(!c||!finite(origin)||!nautilus::valid_unit(direction))return NAUTILUS_INVALID_ARGUMENT;
    return c->active()->set_aim_ray(origin,direction)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error nautilus_get_arrows(const nautilus_context* c,nautilus_arrow* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    *written=static_cast<uint32_t>(c->active()->arrow_count());
    if(!out)return NAUTILUS_OK;
    if(capacity<*written)return NAUTILUS_BUFFER_TOO_SMALL;
    c->active()->read_arrows({out,capacity});return NAUTILUS_OK;
}
nautilus_error nautilus_get_scenery(const nautilus_context* c,nautilus_scenery* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    const auto rows=c->active()->scenery();*written=static_cast<uint32_t>(rows.size());
    if(!out)return NAUTILUS_OK;
    if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
    std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;
}
nautilus_error nautilus_get_player_attributes(const nautilus_context* c,nautilus_player_attributes* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->player_attributes();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_inventory_revision(const nautilus_context* c,uint64_t* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    *out=c->active()->inventory_revision();return NAUTILUS_OK;
}
nautilus_error nautilus_get_player_inventory(const nautilus_context* c,nautilus_player_inventory_state* state,
    nautilus_player_item* out,uint32_t capacity){
    if(!c||!state||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        const auto& snapshot=c->active()->player_inventory_view();
        *state=snapshot.state;
        if(!out)return NAUTILUS_OK;
        if(snapshot.items.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(snapshot.items.begin(),snapshot.items.end(),out);return NAUTILUS_OK;
    });
}
nautilus_error nautilus_set_spatial_query(nautilus_context* c,gamekit_segment_query provider,void* user){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    c->spatial={provider,user};return NAUTILUS_OK;
}
nautilus_error nautilus_capture_actor_simulation(nautilus_context* c,const char** data,uint32_t* size){
    if(!c||!data||!size)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        auto view=c->active()->player_view(c->active()->primary_session(),false);
        if(!view)return NAUTILUS_DENIED;
        c->actor_simulation_bytes=std::move(view->actor_simulation);
        *data=c->actor_simulation_bytes.data();*size=static_cast<uint32_t>(c->actor_simulation_bytes.size());
        return NAUTILUS_OK;
    });
}
nautilus_error nautilus_enable_planet_physics(nautilus_context* c){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->host->enable_native_physics();});
}
nautilus_error nautilus_set_motion_provider(nautilus_context* c,gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user){
    if(!c||(bool(surface)!=bool(vertical)))return NAUTILUS_INVALID_ARGUMENT;
    c->surface_motion=surface;c->vertical_motion=vertical;c->motion_user=user;
    return NAUTILUS_OK;
}
nautilus_error nautilus_set_pose_sampler(nautilus_context* c,nautilus_pose_sampler provider,void* user){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    c->active()->set_pose_sampler(provider,user);
    const auto result=guard([&]{c->active()->validate_pose_sampler();return NAUTILUS_OK;});
    if(result!=NAUTILUS_OK){c->active()->set_pose_sampler(c->pose_sampler,c->pose_user);return result;}
    c->pose_sampler=provider;c->pose_user=user;return NAUTILUS_OK;
}
uint32_t nautilus_gear_count(const nautilus_context* c){return c?c->active()->gear_count():0;}
nautilus_error nautilus_get_gear_info(const nautilus_context* c,uint32_t gear,nautilus_gear_info* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->gear_info(gear,*out)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;});
}
nautilus_error nautilus_get_weapon_geometry(const nautilus_context* c,uint32_t gear,nautilus_weapon_geometry* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->weapon_geometry(gear,*out)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;});
}
nautilus_error nautilus_get_equipped_gears(const nautilus_context* c,uint32_t* out,uint32_t capacity){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    if(capacity<NAUTILUS_SLOT_COUNT)return NAUTILUS_BUFFER_TOO_SMALL;
    c->active()->read_equipped_gears(out);return NAUTILUS_OK;
}
nautilus_error nautilus_bind_quickslot_item(nautilus_context* c,uint32_t slot,uint64_t item){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->bind_quickslot_item(slot,item);});
}
nautilus_error nautilus_get_instance_quickbar(const nautilus_context* c,nautilus_instance_quickbar* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->instance_quickbar();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_quickbar(const nautilus_context* c,nautilus_quickbar* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->quickbar();return NAUTILUS_OK;});
}
nautilus_error nautilus_bind_quickslot(nautilus_context* c,uint32_t slot,uint32_t gear){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->bind_quickslot(slot,gear);});
}
nautilus_error nautilus_swap_quickslots(nautilus_context* c,uint32_t first,uint32_t second){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->swap_quickslots(first,second);});
}
nautilus_error nautilus_equip_item(nautilus_context* c,uint64_t id,int32_t target_slot){if(!c)return NAUTILUS_INVALID_ARGUMENT;return guard([&]{return c->active()->equip_item(id,target_slot);});}
nautilus_error nautilus_unequip_slot(nautilus_context* c,uint32_t slot,int32_t bag,uint32_t cell){if(!c)return NAUTILUS_INVALID_ARGUMENT;return guard([&]{return c->active()->unequip_slot(slot,bag,cell);});}
nautilus_error nautilus_move_item(nautilus_context* c,uint64_t id,uint32_t bag,uint32_t cell){if(!c)return NAUTILUS_INVALID_ARGUMENT;return guard([&]{return c->active()->move_item(id,bag,cell);});}
nautilus_error nautilus_rename_bag(nautilus_context* c,uint32_t bag,const char* name){if(!c||!name)return NAUTILUS_INVALID_ARGUMENT;return guard([&]{return c->active()->rename_bag(bag,name);});}
void nautilus_destroy(nautilus_context* c){delete c;}
nautilus_error nautilus_submit_input(nautilus_context* c,int32_t walk,int32_t steer,uint32_t flags,uint32_t action){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->host->submit_input(walk,steer,flags,action);});
}
nautilus_error nautilus_submit_motion(nautilus_context* c,nautilus_vec3 movement,nautilus_vec3 facing,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(!c||!nautilus::valid_input_direction(movement)||!nautilus::valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        const auto result=c->host->submit_input(nautilus::dot(movement,movement)>0,0,flags,action,locked_id);
        if(result==NAUTILUS_OK)c->active()->set_motion(movement,facing,action);
        return result;
    });
}
nautilus_error nautilus_set_focus_actor(nautilus_context* c,uint64_t id){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    c->active()->set_focus_actor(id);return NAUTILUS_OK;
}
nautilus_error nautilus_get_lod(const nautilus_context* c,nautilus_lod_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    *out=c->active()->lod_state();return NAUTILUS_OK;
}
nautilus_error nautilus_set_profiling(nautilus_context* c,uint32_t enabled){
    if(!c||enabled>1)return NAUTILUS_INVALID_ARGUMENT;
    c->active()->set_profiling(enabled!=0);return NAUTILUS_OK;
}
nautilus_error nautilus_get_performance(const nautilus_context* c,nautilus_performance_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    *out=c->active()->performance();return NAUTILUS_OK;
}
nautilus_error nautilus_update(nautilus_context* c,double elapsed_ms,uint32_t* steps){
    if(!c||!steps||!std::isfinite(elapsed_ms)||elapsed_ms<0)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{c->active()->set_spatial_query(c->spatial);c->active()->set_motion_provider(c->surface_motion,c->vertical_motion,c->motion_user);c->active()->set_pose_sampler(c->pose_sampler,c->pose_user);*steps=c->host->update(elapsed_ms);return NAUTILUS_OK;});
}
const char* nautilus_tuning_error(const nautilus_context* c){return c?c->tuning_error.c_str():"游戏尚未启动";}
nautilus_error nautilus_apply_rules(nautilus_context* c,const char* root,const char* path,uint32_t validate_only){
    if(!c||!root||!path)return NAUTILUS_INVALID_ARGUMENT;
    try{
        c->tuning_error.clear();
        c->host->apply_rules(std::filesystem::path(reinterpret_cast<const char8_t*>(root)),path,validate_only!=0);
        return NAUTILUS_OK;
    }catch(const std::exception& e){c->tuning_error=e.what();return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_apply_section(nautilus_context* c,const char* key,const char* yaml,uint32_t validate_only){
    if(!c||!key||!yaml)return NAUTILUS_INVALID_ARGUMENT;
    try{
        c->tuning_error.clear();
        c->host->apply_section(key,yaml,validate_only!=0);
        return NAUTILUS_OK;
    }catch(const std::exception& e){c->tuning_error=e.what();return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_pause(nautilus_context* c){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{c->host->pause_local();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_snapshot(const nautilus_context* c,nautilus_snapshot* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->snapshot_header();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_actors(const nautilus_context* c,nautilus_actor* out,uint32_t capacity){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    if(capacity<c->active()->actor_count())return NAUTILUS_BUFFER_TOO_SMALL;
    return guard([&]{c->active()->read_actors({out,capacity});return NAUTILUS_OK;});
}
nautilus_error nautilus_get_bag_names(const nautilus_context* c,nautilus_bag_name* out,uint32_t capacity){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    const auto& names=c->active()->bag_names();
    if(capacity<names.size())return NAUTILUS_BUFFER_TOO_SMALL;
    for(size_t i=0;i<names.size();++i){
        std::copy(names[i].begin(),names[i].end(),out[i].text);
        out[i].text[names[i].size()]='\0';
    }
    return NAUTILUS_OK;
}
nautilus_error nautilus_get_bushes(const nautilus_context* c,nautilus_bush* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto b=c->active()->bush_view();if(b.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        if(!b.empty())std::copy(b.begin(),b.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_read_events(nautilus_context* c,nautilus_event* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*written=capacity?c->active()->read_events({out,capacity}):0;return NAUTILUS_OK;});
}
nautilus_error nautilus_read_impacts(nautilus_context* c,nautilus_impact* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*written=capacity?c->active()->read_impacts({out,capacity}):0;return NAUTILUS_OK;});
}
nautilus_error nautilus_get_attack_state(const nautilus_context* c,nautilus_attack_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->attack_state();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_shop(const nautilus_context* c,nautilus_shop_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->shop();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_home(const nautilus_context* c,nautilus_home_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->home_state();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_buildings(const nautilus_context* c,nautilus_building* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto rows=c->active()->buildings();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        if(!rows.empty())std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;});
}
uint32_t nautilus_is_construction_tool_equipped(const nautilus_context* c){
    return c&&c->active()->construction_tool_equipped();
}
nautilus_error nautilus_get_build_kinds(const nautilus_context* c,uint32_t* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]()->nautilus_error{const auto& rows=c->active()->building_definitions();*written=static_cast<uint32_t>(rows.size());
        if(!out)return NAUTILUS_OK;if(capacity<rows.size())return NAUTILUS_BUFFER_TOO_SMALL;
        for(size_t i=0;i<rows.size();++i)out[i]=rows[i].id;return NAUTILUS_OK;});
}
nautilus_error nautilus_get_build_option(const nautilus_context* c,uint32_t kind,nautilus_build_option* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->build_option(kind,*out)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;});
}
nautilus_error nautilus_get_home_process(const nautilus_context* c,uint32_t kind,nautilus_home_process* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->home_process(kind,*out)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;});
}
nautilus_error nautilus_preview_building(const nautilus_context* c,uint32_t kind,double angle,nautilus_building* out,uint32_t* allowed){
    if(!c||!out||!allowed||!c->active()->building_definition(kind)||!std::isfinite(angle))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        *allowed=c->active()->preview_building(kind,angle,*out);
        return NAUTILUS_OK;
    });
}
nautilus_error nautilus_craft_building(nautilus_context* c,uint32_t kind){
    if(!c||!c->active()->building_definition(kind))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return construction_result(c->active()->craft_building(kind));});
}
nautilus_error nautilus_place_building(nautilus_context* c,uint32_t kind,double angle,uint32_t scope){
    if(!c||!c->active()->building_definition(kind)||!std::isfinite(angle)||scope>NAUTILUS_ASSET_SHARED)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return construction_result(c->active()->place_building(kind,angle,scope));});
}
nautilus_error nautilus_remove_building(nautilus_context* c,uint64_t id){
    if(!c||!id)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return construction_result(c->active()->remove_building(id));});
}
nautilus_error nautilus_upgrade_building(nautilus_context* c,uint64_t id,uint64_t revision){
    if(!c||!id||!revision)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->upgrade_building(id,revision);});
}
nautilus_error nautilus_get_production_jobs(const nautilus_context* c,uint64_t id,nautilus_production_job* out,uint32_t capacity,uint32_t* written){
    if(!c||!id||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    *written=0;
    return guard([&]() -> nautilus_error{
        std::vector<nautilus_production_job> rows;
        const auto error=c->active()->production_jobs(id,rows);if(error!=NAUTILUS_OK)return error;
        *written=static_cast<uint32_t>(rows.size());
        if(!out)return NAUTILUS_OK;
        if(capacity<rows.size())return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;
    });
}
nautilus_error nautilus_get_building_access(const nautilus_context* c,uint64_t id,nautilus_asset_access* out){
    if(!c||!out||!id)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->building_access(id,*out);});
}
nautilus_error nautilus_set_building_access(nautilus_context* c,uint64_t id,uint32_t scope,uint64_t revision){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->set_building_access(id,scope,revision);});
}
nautilus_error nautilus_grant_building_access(nautilus_context* c,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
    if(!c||!c->host->directory().players().contains(member))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->grant_building_access(id,member,rights,revision);});
}
nautilus_error nautilus_get_facility(const nautilus_context* c,uint64_t id,nautilus_facility_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->facility_state(id,*out);});
}
nautilus_error nautilus_get_warehouse_items(const nautilus_context* c,uint64_t id,nautilus_player_item* out,uint32_t capacity,uint32_t* written){
    if(!c||!id||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    *written=0;
    return guard([&]() -> nautilus_error {
        std::vector<nautilus_player_item> rows;
        const auto error=c->active()->warehouse_items(id,rows);
        if(error!=NAUTILUS_OK)return error;
        *written=static_cast<uint32_t>(rows.size());
        if(!out)return NAUTILUS_OK;
        if(capacity<rows.size())return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(rows.begin(),rows.end(),out);
        return NAUTILUS_OK;
    });
}
nautilus_error nautilus_facility_action(nautilus_context* c,uint64_t id,uint32_t op,uint64_t item,uint32_t count){
    if(!c||!((op>=NAUTILUS_DEPOSIT&&op<=NAUTILUS_CLAIM_JOB)||op==NAUTILUS_USE_PILL||op==NAUTILUS_CANCEL_JOB))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->facility_action(id,op,item,count);});
}
nautilus_error nautilus_get_planet(const nautilus_context* c,nautilus_planet_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->planet_state();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_terrain(const nautilus_context* c,nautilus_terrain_sample* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{auto rows=c->active()->terrain();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_get_resources(const nautilus_context* c,nautilus_resource* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{auto rows=c->active()->resources();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_create_universe(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t planet_type_id,uint32_t starter_kit,nautilus_context** out){
    if(!root||!*root||!out||!player_id||!planet_id||starter_kit>1)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto c=std::make_unique<nautilus_context>();c->root=std::filesystem::path(reinterpret_cast<const char8_t*>(root));
        c->host=nautilus::GameHost::create_local(c->root,seed,player_id,planet_id,planet_type_id,starter_kit!=0);
        *out=c.release();return NAUTILUS_OK;
    }catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_get_universe(const nautilus_context* c,nautilus_universe_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;return guard([&]{*out=c->host->state();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_planets(const nautilus_context* c,nautilus_planet_record* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto rows=c->host->planets();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        for(size_t i=0;i<rows.size();++i)out[i]=rows[i].data;return NAUTILUS_OK;});
}
nautilus_error nautilus_get_weather(const nautilus_context* c,uint64_t id,nautilus_weather_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return c->host->get_weather(id,*out)?NAUTILUS_OK:NAUTILUS_UNKNOWN_PLANET;
}
nautilus_error nautilus_travel(nautilus_context* c,uint64_t id,uint32_t action){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->host->travel(id,action);});
}
nautilus_error nautilus_capture_save(nautilus_context* c,const char** data,uint32_t* size){
    if(data)*data=nullptr;
    if(size)*size=0;
    if(!c||!data||!size)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        auto bytes=c->host->save();
        if(bytes.size()>UINT32_MAX)return NAUTILUS_BUFFER_TOO_SMALL;
        c->save_bytes.swap(bytes);
        *data=c->save_bytes.data();
        *size=static_cast<uint32_t>(c->save_bytes.size());
        return NAUTILUS_OK;
    });
}
nautilus_error nautilus_restore_universe(nautilus_context* c,const char* data,uint32_t size){
    if(!c||!data||!size)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto next=nautilus::GameHost::restore(c->host->data_root(),{data,size});
        if(!next->has_local_view())return NAUTILUS_INVALID_SAVE;
        if(c->host->uses_native_physics()&&next->enable_native_physics()!=NAUTILUS_OK)return NAUTILUS_INTERNAL_ERROR;
        c->host=std::move(next);return NAUTILUS_OK;
    }
    catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_INVALID_SAVE;}
}
}
