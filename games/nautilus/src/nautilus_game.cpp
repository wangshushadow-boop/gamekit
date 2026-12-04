#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include "nautilus/controllers/ai_controller.hpp"
#include "gamekit/character/template_loader.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>

namespace nautilus {
namespace ch=gamekit::character;
namespace inv=gamekit::inventory;
namespace {
constexpr const char* kinds[]={"player","rabbit","beast"};
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
Game::Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style)
    :config_(load_config(root/"world.yaml")),scheduler_(load_performance_config(root/"templates/performance.yaml")),significance_(load_lod_config(root/"templates/lod.yaml")),group_rules_(load_group_rules(root/"templates/action/groups.yaml")),planet_(root,style,seed,config_.radius),combat_system_(seed),action_system_(config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,spatial_system_,combat_system_,load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),action_effects()),player_id_(player_id),planet_id_(planet_id),climate_(load_planet_climate(root,style)),weather_schedule_(climate_,planet_.seed(),planet_id_){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    for(auto kind:kinds) {
        auto d=value(ch::load_template(root/"templates/character"/(std::string(kind)+".yaml")));
        require(characters_.register_template(std::move(d))==ch::CharacterError::none,"character template");
    }
    inventory_system_.load_templates(root);
    ability_system_.load(root);
    weapon_system_.load(root,ability_system_,inventory_system_.catalog());
    const auto starter=inventory_system_.gear_index(config_.starter_main_hand);
    require(starter>=0&&inventory_system_.gear_slot(starter)==gamekit::equipment::Slot::main_hand,"starter main hand catalog");
    std::array<bool,NAUTILUS_SLOT_COUNT> starter_slots{};
    // 装备定义是权威；启动时拒绝主手缺少能力或错误的能力槽位。
    for(uint32_t i=0;i<inventory_system_.gear_count();++i){
        const auto& p=weapon_system_.profile(i+1);
        const auto slot=inventory_system_.gear_slot(i);
        require((slot==gamekit::equipment::Slot::main_hand)==(p.moveset_index!=0),"main hand ability mapping");
        require(!p.guard||slot==gamekit::equipment::Slot::off_hand,"guard ability slot");
        const auto& row=inventory_system_.catalog().at(i);
        if(row.starter_equip){const auto j=static_cast<size_t>(slot);require(!starter_slots[j]&&slot!=gamekit::equipment::Slot::main_hand,"starter slot conflict");starter_slots[j]=true;}
        const auto* moveset=ability_system_.moveset(p.moveset_index);
        require(!moveset||moveset->hit_type!=HitType::sweep||!row.blade.empty(),"sweep blade profile");
    }
    economy_system_.initialize(root,config_);
    inventory_system_.create_merchant();
    combat_system_.load_rules(root);
    npc_system_.load_rules(root);
    inventory_system_.create_player_bags();
    require(add_player("nautilus_tool",1)==inv::InventoryError::none,"create tool");
    actors_.assign_id(0,create_actor(NAUTILUS_PLAYER));inventory_system_.attach(actors_.player().id);
    require(equip_definition(static_cast<uint32_t>(inventory_system_.gear_index("nautilus_tool"))),"initial tool");
    const double x[]={1,4,7},z[]={-3,-6,-8};
    for(size_t i=1;i<actors_.size();++i){
        auto& a=actors_[i];a.kind=i==1?NAUTILUS_RABBIT:NAUTILUS_BEAST;
        a.pose=a.nest=place(x[i-1],z[i-1],config_.radius);actors_.assign_id(i,create_actor(a.kind));
    }
    bushes_.push_back({place(0,-1.7,config_.radius).p,0});
    rock_=place(4,-9,config_.radius).p;home_=place(-3,-2,config_.radius).p;
    init_home();init_scenery();spawn_wildlife();rebuild_spatial();refresh_obstacles();
    for(auto& actor:actors_)actor.state.configure(group_rules_);
}
uint64_t Game::create_actor(uint32_t kind,std::string_view faction){
    return value(characters_.create(std::string("nautilus_")+kinds[kind],faction));
}
void Game::respawn(size_t index){
    auto& a=actors_[index];
    // 完整会话拥有各模块；死亡实例不复活，工具仍保留原物品 ID。
    InventorySystem::Recovery recovery{};
    const auto old_id=a.id;
    const auto faction=value(characters_.get_snapshot(old_id)).faction;
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> npc_gear{};
    if(index==0)recovery=inventory_system_.release_for_respawn(a.id);
    else{
        for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)npc_gear[i]=inventory_system_.worn_for(a.id,i);
        inventory_system_.release_npc(a.id);
        action_system_.clear_actor_actions(a);
    }
    combat_executor_.remove_arrows(old_id);
    require(characters_.destroy(a.id)==ch::CharacterError::none,"destroy actor");
    actors_.assign_id(index,create_actor(a.kind,faction));a.pose=a.nest;a.target_id=0;
    if(index==0)inventory_system_.attach(a.id);
    if(index!=0){a.set_mode(NAUTILUS_IDLE);if(a.combat)*a.combat={};for(auto gear:npc_gear)if(gear)require(inventory_system_.equip_npc(a.id,gear),"NPC respawn gear");}
    else a.mode=NAUTILUS_IDLE;
    a.status.clear();a.ai_perceived=a.ai_goal_valid=false;a.ai_food.reset();a.ai_follow=a.ai_observed_player=0;
    a.simulation_lod=0;a.idle_steps=0;a.last_decision_tick=a.last_perception_tick=0;
    spatial_system_.update_actor(actors_,a);
    if(index==0){
        combat_state().bow_sight_.reset();
        action_system_.clear_actor_actions(a);player_state().actions_.clear();player_actor().height_=player_actor().vertical_speed_=0;player_actor().status.guard_stun=combat_state().counter_left_=0;player_actor().stance_=NAUTILUS_WALK;
        combat_state().guard_held_=combat_state().perfect_guard_used_=false;combat_state().guard_age_=combat_state().stamina_regen_delay_=0;player_state().jump_charge_s_=0;
        player_state().air_jump_ready_=player_state().air_jump_press_=false;
        inventory_system_.restore_after_respawn(a.id,recovery);
    }
}
void Game::say(uint32_t message){
    message_=message;
    if(events_.size()==128)events_.pop_front();
    events_.push_back({tick_,message,0});
}
ActionEffects Game::action_effects() noexcept{
    return {this,
        [](void* u,ActorId source,ActorId target){static_cast<Game*>(u)->combat_executor_.select_melee_target(source,target);},
        [](void* u,ActorId source,double charge){static_cast<Game*>(u)->combat_executor_.loose_arrow(source,charge);},
        [](void* u,const ActorCommand& command){static_cast<Game*>(u)->dispatch_world_command(command);},
        [](void* u,uint32_t message){static_cast<Game*>(u)->say(message);},
        [](void* u){static_cast<Game*>(u)->desired_item_=0;}};
}
void Game::dispatch_world_command(const ActorCommand& action){
    if(action.kind>=NAUTILUS_QUICKSLOT_1&&action.kind<=NAUTILUS_QUICKSLOT_4){select_quickslot(action.kind-NAUTILUS_QUICKSLOT_1);return;}
    switch(action.kind){
        case NAUTILUS_INTERACT:interact();break;case NAUTILUS_PLANT:plant();break;
        case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:trade(action.kind);break;
        case NAUTILUS_EQUIP_TOOL:equip_tool();break;case NAUTILUS_EQUIP_BASIC_TOOL:equip_tool(false);break;
        case NAUTILUS_GATHER_WOOD:gather(NAUTILUS_WOOD);break;case NAUTILUS_GATHER_STONE:gather(NAUTILUS_STONE);break;
        case NAUTILUS_CRAFT_BENCH:craft(NAUTILUS_BENCH);break;case NAUTILUS_CRAFT_CABIN:craft(NAUTILUS_CABIN);break;
        case NAUTILUS_PLACE_BENCH:place_building(NAUTILUS_BENCH);break;case NAUTILUS_PLACE_CABIN:place_building(NAUTILUS_CABIN);break;
        case NAUTILUS_REMOVE_BUILDING:remove_building();break;default:break;
    }
}
// 组合根只接线跨系统效果，不在 NPC 中暴露 Game 的私有状态。
NpcEffects Game::npc_effects() noexcept{
    return {this,
        [](void* u,ActorRuntime& actor,double dt){return static_cast<Game*>(u)->combat_executor_.advance_innate(actor,dt);},
        [](void* user,size_t index){static_cast<Game*>(user)->respawn(index);},
        [](void* user,uint32_t message){static_cast<Game*>(user)->say(message);},
        [](void* user,ActorId id)noexcept{
            const auto& g=*static_cast<Game*>(user);
            const auto& c=g.combat_state();
            return id==g.focus_actor_||id==c.melee_target_.value_or(0)||id==c.attack_press_target_||g.combat_executor_.arrow_count()!=0;
        },
        [](void* u,const ActorCommand& command){return static_cast<Game*>(u)->action_system_.request_attack(command);},
        [](void* u,ActorRuntime& actor,double dt){return static_cast<Game*>(u)->combat_executor_.update_npc_weapon(actor,dt);},
        [](void* u,ActorId source,ActorId target){return static_cast<Game*>(u)->action_system_.can_attack(source,target);},
        [](void* u,const ActorRuntime& a)noexcept{return static_cast<Game*>(u)->combat_executor_.npc_weapon_range(a);}};
}
void Game::prepare(ActorId source,ActorId target){
    npc_system_.prepare(AIController::attack(source,target),npc_effects());
}
void Game::update_npcs(double dt){
    double critical=std::max({config_.reach,config_.melee_assist_range_m,config_.beast_alert_range_m,config_.bow_range_m});
    critical=std::max(critical,weapon_system_.max_range(config_,combat_system_.normal_rule().range_m));
    NpcStep step{actors_,characters_,config_,scheduler_,significance_,ability_system_,action_system_.status_rules(),
        spatial_system_,movement_system_,profiler_,bushes_,environment_,tick_,friendship_,critical+2,npc_effects()};
    npc_system_.update(step,dt);
}
CombatEffects Game::combat_effects() noexcept{
    return {this,
        [](void* u,size_t index){static_cast<Game*>(u)->respawn(index);},
        [](void* u,ActorId from,ActorId to){static_cast<Game*>(u)->prepare(from,to);},
        [](void* u,uint32_t message){static_cast<Game*>(u)->say(message);},
        [](void* u,const nautilus_resource& resource){return static_cast<Game*>(u)->can_gather_resource(resource);},
        [](void* u,nautilus_resource& resource){static_cast<Game*>(u)->collect_resource(resource);}};
}
void Game::step(double dt){
    ++tick_;
    {Profiler::Scope timer(profiler_,Profiler::world);set_time(universe_tick_+1);}
    action_system_.tick_player_status(dt);
    {Profiler::Scope timer(profiler_,Profiler::action);action_system_.process_action_requests(dt);update_weapon_switch(dt);}
    {Profiler::Scope timer(profiler_,Profiler::spatial);refresh_obstacles();}
    double speed;
    {Profiler::Scope timer(profiler_,Profiler::movement);speed=movement_system_.update_player(dt,action_system_,action_system_.has_projectile(inventory_system_.worn(0)));}
    {Profiler::Scope timer(profiler_,Profiler::combat);combat_executor_.update_player_attack(dt,speed);combat_executor_.advance_arrows(dt);}
    {Profiler::Scope timer(profiler_,Profiler::world);advance_cooldowns(dt);update_ecology();}
    {Profiler::Scope timer(profiler_,Profiler::npc);update_npcs(dt);}
    {Profiler::Scope timer(profiler_,Profiler::action);combat_executor_.finish_player_attack(desired_item_!=0);}
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return PlayerController::submit(actors_.player(),walk,steer,flags,action,locked_id);
}
void Game::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    PlayerController::set_motion(actors_.player(),movement,facing,action);
}
uint32_t Game::update(double elapsed_ms){
    profiler_.begin(elapsed_ms);npc_system_.begin_frame();
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step(.02);
    profiler_.end(steps,clock_.backlog(),clock_.dropped());
    return steps;
}
void Game::pause(){
    clock_.reset();
    action_system_.pause();
}
}
