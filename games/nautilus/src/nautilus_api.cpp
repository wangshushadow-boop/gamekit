#include "nautilus/universe.hpp"
#include "nautilus/actor/action_motion.hpp"
#include "nautilus/actor/native_prediction.hpp"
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
    std::unique_ptr<nautilus::Universe> universe;
    gamekit::spatial::SpatialQuery spatial{};
    gamekit_surface_motion surface_motion=nullptr;
    gamekit_vertical_motion vertical_motion=nullptr;
    void* motion_user=nullptr;
    nautilus_pose_sampler pose_sampler=nullptr;
    void* pose_user=nullptr;
    nautilus::Game* active() noexcept{return &universe->game();}
    const nautilus::Game* active()const noexcept{return &universe->game();}
};
static_assert(sizeof(gamekit_surface_motion_request)==80 && offsetof(gamekit_surface_motion_request,distance_m)==48 &&
    offsetof(gamekit_surface_motion_request,avoid)==72 && offsetof(gamekit_surface_motion_request,slide)==76);
static_assert(sizeof(gamekit_surface_motion_result)==56 && offsetof(gamekit_surface_motion_result,blocked)==48);
static_assert(sizeof(nautilus_actor)==80 && offsetof(nautilus_actor,id)==48 && offsetof(nautilus_actor,kind)==68);
static_assert(sizeof(nautilus_snapshot)==128 && offsetof(nautilus_snapshot,dodge_phase)==120);
static_assert(sizeof(nautilus_shop_state)==80);
static_assert(sizeof(nautilus_resource)==40 && sizeof(nautilus_building)==64 && sizeof(nautilus_home_state)==56);
static_assert(sizeof(nautilus_build_option)==80 && sizeof(nautilus_facility_state)==32);
static_assert(sizeof(nautilus_home_process)==152 && offsetof(nautilus_home_process,input_name)==24);
static_assert(sizeof(nautilus_planet_state)==32 && sizeof(nautilus_terrain_sample)==8);
static_assert(sizeof(nautilus_planet_record)==56 && sizeof(nautilus_universe_state)==40 && sizeof(nautilus_weather_state)==48);
static_assert(sizeof(nautilus_bush)==32 && sizeof(nautilus_event)==16);
static_assert(sizeof(nautilus_player_attributes)==32);
static_assert(sizeof(nautilus_player_inventory_state)==40 && offsetof(nautilus_player_inventory_state,bag_slots)==24);
static_assert(sizeof(nautilus_player_item)==192 && offsetof(nautilus_player_item,definition_id)==16 && offsetof(nautilus_player_item,category)==144 && offsetof(nautilus_player_item,target_slot)==176);
namespace {
int32_t heavy_release_row(const nautilus_command_gate* gates,uint32_t count,nautilus::InputChannel channel,double hold,double threshold){
    const auto heavy=nautilus::attack_command(channel,true);
    for(uint32_t i=0;i<count;++i)
        if(nautilus::heavy_release(hold,threshold,gates[i].command==heavy))return static_cast<int32_t>(i);
    return -1;
}
}
extern "C" nautilus_attack_sample nautilus_sample_attack(const nautilus_command_gate* gates,uint32_t count,
    int32_t row,double age,double elapsed,double prepare_s,double heavy_s){
    using namespace nautilus;
    if(!gates||row<0||static_cast<uint32_t>(row)>=count)return {-1,NAUTILUS_ATTACK_IDLE,-1.,0.};
    const auto& action=gates[row];
    nautilus_attack_state state{};
    const auto channel=attack_channel(action.command);
    if(action.command==attack_press_command(channel)){
        const double hold=attack_hold(0.,age,action.duration);
        state.stage=preparation_stage(hold,heavy_s);
        state.attack_charge_phase=hold/action.duration;
        state.attack_prepare_fraction=preparation_pose(age,hold,prepare_s,action.duration);
        const auto heavy=heavy_release_row(gates,count,channel,hold,heavy_s);
        if(!action.projectile&&heavy>=0)row=heavy;
    }else{
        state.elapsed_s=elapsed+age;state.duration_s=action.duration;state.windup_s=action.windup;
        state.stage=swing_stage(state.elapsed_s,state.windup_s,action.active);
    }
    return {row,state.stage,attack_pose_phase(state,action.projectile,gates[row].contact),state.attack_charge_phase};
}
// 从最近的权威快照重放未确认输入。装备、体力和候选招式始终取自该快照。
extern "C" nautilus_prediction nautilus_predict_action(const nautilus_command_gate* gates,uint32_t count,
    const nautilus_command_gate* poses,uint32_t pose_count,const nautilus_predicted_input* pending,uint32_t pending_count,
    uint32_t command,uint32_t flags,uint32_t moving,uint32_t airborne,double now_s,double prepare_s,double heavy_s,double charge_s){
    using namespace nautilus;
    namespace tag=action_tags;
    nautilus_prediction result{-1,0,NAUTILUS_WALK,airborne,0.};
    if((!gates&&count)||(!poses&&pose_count)||(!pending&&pending_count))return result;
    const nautilus_command_gate* active=nullptr;
    double began=0.,offset=0.,spent=0.;
    bool replaced_prepare=false;
    const auto jump_bits=tag::air_jump_ready|tag::air_jump_press;
    auto jump_tags=(count?gates[0].tags:pose_count?poses[0].tags:0)&jump_bits;
    for(uint32_t i=0;i<pending_count;++i){
        const auto& input=pending[i];
        if(input.stance==NAUTILUS_GUARD){
            replaced_prepare=true;
            if(active&&(active->started_tags&tag::attacking))active=nullptr;
        }
        const bool started=input.row>=0&&static_cast<uint32_t>(input.row)<count;
        jump_tags=tag::apply_jump_input(jump_tags,input.command,input.air_jump,started);
        if(!started)continue;
        const auto& row=gates[input.row];
        spent+=row.cost;
        if(input.command==NAUTILUS_JUMP){
            result.airborne=true;replaced_prepare=true;
            if(active&&(active->started_tags&tag::attacking))active=nullptr;
        }else if(row.started_tags){
            active=&row;began=input.time_s;offset=input.elapsed;replaced_prepare=true;
        }
    }
    const double age=std::max(0.,now_s-began);
    auto occupied=active?active->started_tags:0;
    uint32_t cancellations=0;
    const bool preparing=active&&active->command==attack_press_command(attack_channel(active->command));
    if(active){
        if(preparing)cancellations=ActionQueries::prepare_cancellations(false);
        else{
            std::array<gamekit::action::CancelWindow,3> windows;
            for(size_t i=0;i<windows.size();++i)windows[i]={active->windows[i].mask,active->windows[i].begin_s,active->windows[i].end_s};
            cancellations=gamekit::action::cancel_mask(age+offset,windows);
        }
    }
    if(command==NAUTILUS_JUMP_PRESS)jump_tags=tag::apply_jump_input(jump_tags,command,result.airborne,false);
    uint32_t guard_mask=0;
    for(uint32_t i=0;i<pose_count;++i)
        if(poses[i].command&(NAUTILUS_INPUT_PRIMARY|NAUTILUS_INPUT_SECONDARY))guard_mask|=poses[i].input_mask;
    const auto decide=[&](const nautilus_command_gate& row,gamekit::action::Tags predicted){
        auto tags=row.tags&~(tag::grounded|tag::airborne|tag::moving|tag::guard_input|tag::crouch_input|tag::jump_held);
        if(pending_count)tags=(tags&~(tag::sprinting|tag::crouch_pose|tag::guard_pose))|tag::stance(pending[pending_count-1].stance);
        tags=(tags&~jump_bits)|jump_tags|tag::locomotion(result.airborne,moving)|tag::input(flags,(flags&guard_mask)!=0);
        const CommandGate gate{{0,row.required_tags,row.blocked_tags},static_cast<Admission>(row.permitted),
            static_cast<Admission>(row.blocked),row.reject_tags,row.occupied_tags,row.cancel_action,row.stamina,row.cost};
        const auto admission=gate.decide(tags,predicted,cancellations,spent);
        return admission==Admission::start||admission==Admission::interrupt;
    };
    for(uint32_t i=0;i<pose_count;++i)
        if((flags&poses[i].input_mask)&&decide(poses[i],occupied))result.flags|=poses[i].command;
    result.stance=movement_stance(result.flags,moving);
    uint32_t candidate=command;
    const bool releasing=preparing&&command==attack_release_command(attack_channel(active->command));
    // 新动作已消费或取消了快照中的准备，后续松键不能再次使用旧的释放候选。
    if(command==attack_release_command(attack_channel(command))&&!releasing&&replaced_prepare)return result;
    if(releasing){
        if(!release_ready(age,active->projectile,prepare_s))return result;
        const auto channel=attack_channel(active->command);
        candidate=attack_command(channel,heavy_release_row(gates,count,channel,attack_hold(0.,age,active->duration),heavy_s)>=0);
        occupied=0; // 正式出招前先结束本次准备时间线。
    }

    for(uint32_t i=0;i<count;++i){
        const auto& row=gates[i];
        if(row.command!=candidate)continue;
        if(!decide(row,occupied))continue;
        result.row=static_cast<int32_t>(i);
        result.elapsed=releasing?release_elapsed(row.projectile,row.windup,preparation_pose(age,age,prepare_s,charge_s)):row.elapsed;
        break;
    }
    return result;
}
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
bool valid_building_kind(uint32_t kind){return kind>=NAUTILUS_BENCH&&kind<=NAUTILUS_FURNACE;}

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
    c->active()->set_aim_ray(origin,direction);return NAUTILUS_OK;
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
nautilus_error nautilus_motion_scene_restore_actor(nautilus_motion_scene* scene,const nautilus_context* c,const char* snapshot){
    if(!scene||!c||!snapshot)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return nautilus::restore_actor_prediction(scene,*c->active(),snapshot);});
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
    return guard([&]{return c->universe->enable_planet_physics();});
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
    return guard([&]{return c->universe->submit_input(walk,steer,flags,action);});
}
nautilus_error nautilus_submit_motion(nautilus_context* c,nautilus_vec3 movement,nautilus_vec3 facing,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(!c||!nautilus::valid_input_direction(movement)||!nautilus::valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        const auto result=c->universe->submit_input(nautilus::dot(movement,movement)>0,0,flags,action,locked_id);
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
    return guard([&]{c->active()->set_spatial_query(c->spatial);c->active()->set_motion_provider(c->surface_motion,c->vertical_motion,c->motion_user);c->active()->set_pose_sampler(c->pose_sampler,c->pose_user);*steps=c->universe->update(elapsed_ms);return NAUTILUS_OK;});
}
const char* nautilus_tuning_error(const nautilus_context* c){return c?c->tuning_error.c_str():"游戏尚未启动";}
nautilus_error nautilus_apply_rules(nautilus_context* c,const char* root,const char* path,uint32_t validate_only){
    if(!c||!root||!path)return NAUTILUS_INVALID_ARGUMENT;
    try{
        c->tuning_error.clear();
        c->universe->apply_rules(std::filesystem::u8path(root),path,validate_only!=0);
        return NAUTILUS_OK;
    }catch(const std::exception& e){c->tuning_error=e.what();return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_apply_tuning(nautilus_context* c,uint32_t domain,const char* yaml,uint32_t validate_only){
    if(!c||!yaml||domain>NAUTILUS_TUNING_NPC_COMBAT)return NAUTILUS_INVALID_ARGUMENT;
    try{c->active()->apply_tuning(domain,yaml,validate_only!=0);return NAUTILUS_OK;}
    catch(const std::exception&){return NAUTILUS_INVALID_ARGUMENT;}
}
nautilus_error nautilus_pause(nautilus_context* c){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{c->active()->pause();return NAUTILUS_OK;});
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
nautilus_error nautilus_get_build_option(const nautilus_context* c,uint32_t kind,nautilus_build_option* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->build_option(kind,*out)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;});
}
nautilus_error nautilus_get_home_process(const nautilus_context* c,uint32_t kind,nautilus_home_process* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->active()->home_process(kind,*out)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;});
}
nautilus_error nautilus_preview_building(const nautilus_context* c,uint32_t kind,double angle,nautilus_building* out,uint32_t* allowed){
    if(!c||!out||!allowed||!valid_building_kind(kind)||!std::isfinite(angle))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        *allowed=c->active()->preview_building(kind,angle,*out);
        return NAUTILUS_OK;
    });
}
nautilus_error nautilus_craft_building(nautilus_context* c,uint32_t kind){
    if(!c||!valid_building_kind(kind))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return construction_result(c->active()->craft_building(kind));});
}
nautilus_error nautilus_place_building(nautilus_context* c,uint32_t kind,double angle){
    if(!c||!valid_building_kind(kind)||!std::isfinite(angle))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return construction_result(c->active()->place_building(kind,angle));});
}
nautilus_error nautilus_remove_building(nautilus_context* c,uint64_t id){
    if(!c||!id)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return construction_result(c->active()->remove_building(id));});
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
    if(!c||op<NAUTILUS_DEPOSIT||op>NAUTILUS_USE_PILL)return NAUTILUS_INVALID_ARGUMENT;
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
nautilus_error nautilus_create_universe(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,uint32_t starter_kit,nautilus_context** out){
    if(!root||!*root||!out||!player_id||!planet_id||starter_kit>1||style<NAUTILUS_FOREST||style>NAUTILUS_SNOW)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto c=std::make_unique<nautilus_context>();c->root=std::filesystem::u8path(root);
        c->universe=std::make_unique<nautilus::Universe>(c->root,seed,player_id,planet_id,style,starter_kit!=0);
        *out=c.release();return NAUTILUS_OK;
    }catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_get_universe(const nautilus_context* c,nautilus_universe_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;*out=c->universe->state();return NAUTILUS_OK;
}
nautilus_error nautilus_get_planets(const nautilus_context* c,nautilus_planet_record* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    const auto rows=c->universe->planets();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
    for(size_t i=0;i<rows.size();++i)out[i]=rows[i].data;return NAUTILUS_OK;
}
nautilus_error nautilus_get_weather(const nautilus_context* c,uint64_t id,nautilus_weather_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return c->universe->get_weather(id,*out)?NAUTILUS_OK:NAUTILUS_UNKNOWN_PLANET;
}
nautilus_error nautilus_travel(nautilus_context* c,uint64_t id,uint32_t action){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->universe->travel(id,action);});
}
nautilus_error nautilus_capture_save(nautilus_context* c,const char** data,uint32_t* size){
    if(data)*data=nullptr;
    if(size)*size=0;
    if(!c||!data||!size)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        auto bytes=c->universe->save();
        if(bytes.size()>8*1024*1024)return NAUTILUS_BUFFER_TOO_SMALL;
        c->save_bytes.swap(bytes);
        *data=c->save_bytes.data();
        *size=static_cast<uint32_t>(c->save_bytes.size());
        return NAUTILUS_OK;
    });
}
nautilus_error nautilus_restore_universe(nautilus_context* c,const char* data,uint32_t size){
    if(!c||!data||!size)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto next=nautilus::Universe::restore(c->universe->data_root(),{data,size});
        if(c->universe->uses_planet_physics()&&next->enable_planet_physics()!=NAUTILUS_OK)return NAUTILUS_INTERNAL_ERROR;
        c->universe=std::move(next);return NAUTILUS_OK;
    }
    catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_INVALID_SAVE;}
}
}
