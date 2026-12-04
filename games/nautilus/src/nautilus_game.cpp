#include "nautilus/nautilus_game.hpp"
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
    :config_(load_config(root/"world.yaml")),action_policies_(load_action_policies(root/"templates/action/policies.yaml")),attack_definitions_(load_attack_definitions(root/"templates/combat/actions.yaml")),planet_(root,style,seed,config_.radius),combat_system_(seed),player_id_(player_id),planet_id_(planet_id),climate_(load_planet_climate(root,style)){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    for(auto kind:kinds) {
        auto d=value(ch::load_template(root/"templates/character"/(std::string(kind)+".yaml")));
        require(characters_.register_template(std::move(d))==ch::CharacterError::none,"character template");
    }
    inventory_system_.load_templates(root);
    economy_system_.initialize(root,config_);
    inventory_system_.create_merchant();
    combat_system_.load_rules(root);
    npc_system_.load_rules(root);
    inventory_system_.create_player_bags();
    require(add_player("nautilus_tool",1)==inv::InventoryError::none,"create tool");
    actors_[0].id=create_actor(NAUTILUS_PLAYER);
    require(equip_definition(NAUTILUS_GEAR_TOOL),"initial tool");
    const double x[]={1,4,7},z[]={-3,-6,-8};
    for(size_t i=1;i<actors_.size();++i){
        auto& a=actors_[i];a.kind=i==1?NAUTILUS_RABBIT:NAUTILUS_BEAST;
        a.pose=a.nest=place(x[i-1],z[i-1],config_.radius);a.id=create_actor(a.kind);
    }
    bushes_.push_back({place(0,-1.7,config_.radius).p,0});
    rock_=place(4,-9,config_.radius).p;home_=place(-3,-2,config_.radius).p;
    init_home();init_scenery();spawn_wildlife();refresh_obstacles();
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
    a.id=create_actor(a.kind);a.pose=a.nest;a.mode=NAUTILUS_IDLE;a.timer=0;
    a.hit_stun=a.hit_stun_cooldown=a.push_remaining_m=a.push_remaining_s=a.poise_damage=0;
    if(index==0){
        arrows_.clear();bow_sight_.reset();
        desired_gear_=0;cancel_attack();body_actions_.reset();height_=vertical_speed_=0;guard_stun_=counter_left_=0;stance_=NAUTILUS_WALK;
        guard_held_=perfect_guard_used_=false;guard_age_=stamina_regen_delay_=0;jump_charge_s_=0;
        air_jump_ready_=air_jump_press_=false;
        inventory_system_.restore_after_respawn(a.id,recovery);
    }
}
void Game::say(uint32_t message){
    message_=message;
    if(events_.size()==128)events_.pop_front();
    events_.push_back({tick_,message,0});
}
void Game::step(double dt){
    ++tick_;set_time(universe_tick_+1);
    guard_stun_=std::max(0.,guard_stun_-dt);counter_left_=std::max(0.,counter_left_-dt);
    stamina_regen_delay_=std::max(0.,stamina_regen_delay_-dt);
    process_action_requests(dt);
    update_weapon_switch(dt);
    refresh_obstacles(); // 动态建筑变化在本固定步生效。
    // 保持原有固定步的因果顺序，不改变模拟频率或优先级。
    const auto speed=update_player_movement(dt);
    update_player_attack(dt,speed);
    advance_arrows(dt);
    const auto growth=environment_.plant_growth_multiplier;
    for(auto& bush:bushes_)bush.ready=std::max(0.,bush.ready-dt*growth);
    update_home(dt);
    update_ecology();
    for(size_t i=1;i<actors_.size();++i)update_animal(i,dt);
    finish_player_attack();
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(walk<-1||walk>1||steer<-1||steer>1||flags>31||(action>NAUTILUS_DODGE_FORWARD&&(action<NAUTILUS_HEAVY_ATTACK||action>NAUTILUS_JUMP_PRESS)))return NAUTILUS_INVALID_ARGUMENT;
    if(action&&actions_.size()>=64)return NAUTILUS_QUEUE_FULL;
    if(action)actions_.push_back({action,locked_id});
    movement_.reset();
    walk_=walk;steer_=steer;flags_=flags;return NAUTILUS_OK;
}
void Game::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    movement_=movement;facing_=facing;
    if((action==NAUTILUS_DODGE_FORWARD||action==NAUTILUS_STEP_EVADE)&&!actions_.empty()&&actions_.back().kind==action)
        actions_.back().dodge_direction=movement;
}
uint32_t Game::update(double elapsed_ms){
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step(.02);
    return steps;
}
void Game::pause(){
    desired_gear_=0;if(switching())body_actions_.timeline.cancel();
    bow_sight_.reset();clock_.reset();actions_.clear();body_actions_.buffer.clear();walk_=steer_=0;walk_forward_.reset();movement_.reset();
    if(dodge_elapsed()>=0)body_actions_.timeline.cancel();
    if(preparing_attack())cancel_attack();else clear_attack_input();
    flags_=0;guard_held_=perfect_guard_used_=false;guard_age_=0;jump_charge_s_=0;
    air_jump_press_=false;
    if(stance_==NAUTILUS_DODGE||stance_==NAUTILUS_STEP_DODGE||stance_==NAUTILUS_GUARD)stance_=NAUTILUS_WALK;
}
}
