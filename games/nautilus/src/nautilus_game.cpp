#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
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
    :config_(load_config(root/"world.yaml")),scheduler_(load_performance_config(root/"templates/performance.yaml")),significance_(load_lod_config(root/"templates/lod.yaml")),action_policies_(load_action_policies(root/"templates/action/policies.yaml")),group_rules_(load_group_rules(root/"templates/action/groups.yaml")),status_rules_(load_status_rules(root/"templates/status/effects.yaml")),planet_(root,style,seed,config_.radius),combat_system_(seed),player_id_(player_id),planet_id_(planet_id),climate_(load_planet_climate(root,style)),weather_schedule_(climate_,planet_.seed(),planet_id_){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    for(auto kind:kinds) {
        auto d=value(ch::load_template(root/"templates/character"/(std::string(kind)+".yaml")));
        require(characters_.register_template(std::move(d))==ch::CharacterError::none,"character template");
    }
    inventory_system_.load_templates(root);
    ability_system_.load(root);
    weapon_system_.load(root,ability_system_);
    // 装备定义是权威；启动时拒绝主手缺少能力或错误的能力槽位。
    for(uint32_t i=0;i<NAUTILUS_GEAR_COUNT;++i){
        const auto& p=weapon_system_.profile(i+1);
        const auto slot=inventory_system_.gear_slot(i);
        require((slot==gamekit::equipment::Slot::main_hand)==(p.moveset_index!=0),"main hand ability mapping");
        require(!p.guard||slot==gamekit::equipment::Slot::off_hand,"guard ability slot");
    }
    economy_system_.initialize(root,config_);
    inventory_system_.create_merchant();
    combat_system_.load_rules(root);
    npc_system_.load_rules(root);
    inventory_system_.create_player_bags();
    require(add_player("nautilus_tool",1)==inv::InventoryError::none,"create tool");
    actors_.assign_id(0,create_actor(NAUTILUS_PLAYER));
    require(equip_definition(NAUTILUS_GEAR_TOOL),"initial tool");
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
uint64_t Game::create_actor(uint32_t kind){
    auto id=value(characters_.create(std::string("nautilus_")+kinds[kind]));
    if(kind==NAUTILUS_PLAYER)inventory_system_.attach(id);
    return id;
}
void Game::respawn(size_t index){
    auto& a=actors_[index];
    // 完整会话拥有各模块；死亡实例不复活，工具仍保留原物品 ID。
    InventorySystem::Recovery recovery{};
    if(index==0)recovery=inventory_system_.release_for_respawn(a.id);
    require(characters_.destroy(a.id)==ch::CharacterError::none,"destroy actor");
    actors_.assign_id(index,create_actor(a.kind));a.pose=a.nest;a.target_id=0;
    if(index!=0)a.set_mode(NAUTILUS_IDLE);
    else a.mode=NAUTILUS_IDLE;
    a.status.clear();a.ai_perceived=a.ai_goal_valid=false;a.ai_food.reset();a.ai_follow=a.ai_observed_player=0;
    a.simulation_lod=0;a.idle_steps=0;a.last_decision_tick=a.last_perception_tick=0;
    update_actor_spatial(a);
    if(index==0){
        arrows_.clear();combat_state().bow_sight_.reset();
        clear_actor_actions(a);player_state().actions_.clear();player_actor().height_=player_actor().vertical_speed_=0;player_actor().status.guard_stun=combat_state().counter_left_=0;player_actor().stance_=NAUTILUS_WALK;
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
void Game::step(double dt){
    ++tick_;
    {Profiler::Scope timer(profiler_,Profiler::world);set_time(universe_tick_+1);}
    player_actor().status.tick_common(dt);player_actor().status.tick_hit_stun(dt);combat_state().counter_left_=std::max(0.,combat_state().counter_left_-dt);
    combat_state().stamina_regen_delay_=std::max(0.,combat_state().stamina_regen_delay_-dt);
    {Profiler::Scope timer(profiler_,Profiler::action);process_action_requests(dt);update_weapon_switch(dt);}
    {Profiler::Scope timer(profiler_,Profiler::spatial);refresh_obstacles();}
    double speed;
    {Profiler::Scope timer(profiler_,Profiler::movement);speed=update_player_movement(dt);}
    {Profiler::Scope timer(profiler_,Profiler::combat);update_player_attack(dt,speed);advance_arrows(dt);}
    {Profiler::Scope timer(profiler_,Profiler::world);advance_cooldowns(dt);update_ecology();}
    {Profiler::Scope timer(profiler_,Profiler::npc);update_npcs(dt);}
    {Profiler::Scope timer(profiler_,Profiler::action);finish_player_attack();}
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return PlayerController::submit(actors_.player(),walk,steer,flags,action,locked_id);
}
void Game::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    PlayerController::set_motion(actors_.player(),movement,facing,action);
}
uint32_t Game::update(double elapsed_ms){
    profiler_.begin(elapsed_ms);far_updates_=far_deferred_=0;
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step(.02);
    profiler_.end(steps,clock_.backlog(),clock_.dropped());
    return steps;
}
void Game::pause(){
    desired_gear_=0;if(switching())player_actor().state.equipment().timeline.cancel();
    combat_state().bow_sight_.reset();clock_.reset();player_state().actions_.clear();player_actor().state.body().buffer.clear();player_state().walk_=player_state().steer_=0;player_state().walk_forward_.reset();player_state().movement_.reset();
    if(dodge_elapsed()>=0)player_actor().state.body().timeline.cancel();
    if(preparing_attack())cancel_attack();else clear_attack_input();
    player_state().flags_=0;combat_state().guard_held_=combat_state().perfect_guard_used_=false;combat_state().guard_age_=0;player_state().jump_charge_s_=0;
    player_state().air_jump_press_=false;
    if(player_actor().stance_==NAUTILUS_DODGE||player_actor().stance_==NAUTILUS_STEP_DODGE||player_actor().stance_==NAUTILUS_GUARD)player_actor().stance_=NAUTILUS_WALK;
}
}
