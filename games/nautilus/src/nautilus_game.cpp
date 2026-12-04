#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include "nautilus/controllers/ai_controller.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}
Game::Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style)
    :config_(load_config(root/"world.yaml")),scheduler_(load_performance_config(root/"templates/performance.yaml")),significance_(load_lod_config(root/"templates/lod.yaml")),group_rules_(load_group_rules(root/"templates/action/groups.yaml")),planet_(root,style,seed,config_.radius),combat_system_(seed),action_system_(config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,spatial_system_,combat_system_,load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),action_effects()),player_id_(player_id),planet_id_(planet_id),climate_(load_planet_climate(root,style)),weather_schedule_(climate_,planet_.seed(),planet_id_){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    actor_lifecycle_.register_templates(root);
    inventory_system_.load_templates(root);
    ability_system_.load(root);
    weapon_system_.load(root,ability_system_,inventory_system_.catalog());
    combat_executor_.load_geometry(root);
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
    actor_lifecycle_.initialize_actors();
    world_system_.initialize();actor_lifecycle_.spawn_wildlife();actor_lifecycle_.spawn_combatants(root);
    world_system_.rebuild_spatial();world_system_.refresh_obstacles();
    for(auto& actor:actors_)actor.state.configure(group_rules_);
    step_speeds_.resize(actors_.size());
}
uint32_t Game::weather()const noexcept{return environment_.state.type;}
void Game::set_time(uint64_t tick)noexcept{
    universe_tick_=tick;
    environment_=scheduler_.config().cache_weather?weather_schedule_.at(tick):weather_at(climate_,planet_.seed(),planet_id_,tick);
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
        [](void* u){static_cast<Game*>(u)->player_actor().pending_item=0;}};
}
void Game::dispatch_world_command(const ActorCommand& action){
    if(action.kind>=NAUTILUS_QUICKSLOT_1&&action.kind<=NAUTILUS_QUICKSLOT_4){player_assets_.select_quickslot(action.kind-NAUTILUS_QUICKSLOT_1);return;}
    switch(action.kind){
        case NAUTILUS_INTERACT:world_system_.interact();break;case NAUTILUS_PLANT:world_system_.plant();break;
        case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:player_assets_.trade(action.kind,world_system_.near_shop());break;
        case NAUTILUS_EQUIP_TOOL:player_assets_.equip_tool();break;case NAUTILUS_EQUIP_BASIC_TOOL:player_assets_.equip_tool(false);break;
        case NAUTILUS_GATHER_WOOD:world_system_.gather(NAUTILUS_WOOD);break;case NAUTILUS_GATHER_STONE:world_system_.gather(NAUTILUS_STONE);break;
        case NAUTILUS_CRAFT_BENCH:world_system_.craft(NAUTILUS_BENCH);break;case NAUTILUS_CRAFT_CABIN:world_system_.craft(NAUTILUS_CABIN);break;
        case NAUTILUS_PLACE_BENCH:world_system_.place_building(NAUTILUS_BENCH);break;case NAUTILUS_PLACE_CABIN:world_system_.place_building(NAUTILUS_CABIN);break;
        case NAUTILUS_REMOVE_BUILDING:world_system_.remove_building();break;default:break;
    }
}
// 组合根只接线跨系统效果，不在 NPC 中暴露 Game 的私有状态。
NpcEffects Game::npc_effects() noexcept{
    return {this,
        [](void* u,ActorRuntime& actor,double dt){return static_cast<Game*>(u)->combat_executor_.advance_innate(actor,dt);},
        [](void* user,size_t index){static_cast<Game*>(user)->actor_lifecycle_.respawn(index);},
        [](void* user,uint32_t message){static_cast<Game*>(user)->say(message);},
        [](void* user,ActorId id)noexcept{
            const auto& g=*static_cast<Game*>(user);
            const auto& c=g.combat_state();
            return id==g.focus_actor_||id==c.melee_target_.value_or(0)||id==c.attack_press_target_||g.combat_executor_.arrow_count()!=0;
        },
        [](void* u,const ActorCommand& command){return static_cast<Game*>(u)->action_system_.request_attack(command);},
        [](void* u,ActorRuntime& actor,double dt){return static_cast<Game*>(u)->combat_executor_.update_npc_weapon(actor,dt);},
        [](void* u,ActorId source,ActorId target){return static_cast<Game*>(u)->action_system_.can_attack(source,target);},
        [](void* u,const ActorRuntime& a)noexcept{return static_cast<Game*>(u)->combat_executor_.npc_weapon_range(a);},
        [](void* u,const ActorRuntime& a)noexcept{const auto& g=*static_cast<Game*>(u);return !g.action_system_.has_projectile(g.action_system_.worn(a,0))&&g.weapon_system_.profile(g.action_system_.worn(a,1)).guard;},
        [](void* u,const ActorRuntime& a)noexcept{const auto& g=*static_cast<Game*>(u);const auto gear=g.action_system_.worn(a,0);return g.action_system_.has_projectile(gear)?g.action_system_.projectile_draw(gear):((a.id%3==0)?g.config_.attack_hold_threshold_s+.1:.1);},
        [](void* u,const ActorRuntime& a,uint64_t item)noexcept->double{try{const auto& g=*static_cast<Game*>(u);const auto gear=g.inventory_system_.item_gear_for(a.id,item);return gear?g.weapon_system_.range(gear,g.config_,g.combat_system_.normal_rule().range_m):0.;}catch(...){return 0.;}}};
}
void Game::prepare(ActorId source,ActorId target){
    npc_system_.prepare(AIController::attack(source,target),npc_effects());
}
NpcStep Game::npc_step(){
    double critical=std::max({config_.reach,config_.melee_assist_range_m,config_.beast_alert_range_m,config_.bow_range_m});
    critical=std::max(critical,weapon_system_.max_range(config_,combat_system_.normal_rule().range_m));
    return {actors_,characters_,config_,scheduler_,significance_,ability_system_,action_system_.status_rules(),
        spatial_system_,movement_system_,profiler_,world_system_.bushes(),environment_,tick_,world_system_.friendship(),critical+2,npc_effects()};
}
void Game::update_npcs(double dt){auto step=npc_step();npc_system_.update(step,dt);}
CombatEffects Game::combat_effects() noexcept{
    return {this,
        [](void* u,size_t index){static_cast<Game*>(u)->actor_lifecycle_.respawn(index);},
        [](void* u,ActorId from,ActorId to){static_cast<Game*>(u)->prepare(from,to);},
        [](void* u,uint32_t message){static_cast<Game*>(u)->say(message);},
        [](void* u,const nautilus_resource& resource){return static_cast<Game*>(u)->world_system_.can_gather_resource(resource);},
        [](void* u,nautilus_resource& resource){static_cast<Game*>(u)->world_system_.collect_resource(resource);}};
}
void Game::step(double dt){
    ++tick_;
    {Profiler::Scope timer(profiler_,Profiler::world);set_time(universe_tick_+1);}
    const auto controlled=[](const ActorRuntime& a){return a.control&&a.combat&&a.mode!=NAUTILUS_REST;};
    // 控制者只产生意图；同一固定步阶段对所有武器角色执行，不再分别推进玩家与 NPC。
    {Profiler::Scope timer(profiler_,Profiler::npc);auto step=npc_step();npc_system_.collect_weapon_intents(step);}
    {Profiler::Scope timer(profiler_,Profiler::action);
        for(auto& actor:actors_)if(controlled(actor)){
            action_system_.tick_actor_status(actor,dt);
            action_system_.process_action_requests(actor,dt);
            action_system_.update_switch(actor,dt);
        }
    }
    {Profiler::Scope timer(profiler_,Profiler::spatial);world_system_.refresh_obstacles();}
    {Profiler::Scope timer(profiler_,Profiler::movement);
        for(size_t i=0;i<actors_.size();++i){auto& actor=actors_[i];if(controlled(actor))
            step_speeds_[i]=movement_system_.update_actor(actor,dt,action_system_,action_system_.has_projectile(action_system_.worn(actor,0)));}
    }
    {Profiler::Scope timer(profiler_,Profiler::combat);
        for(size_t i=0;i<actors_.size();++i){auto& actor=actors_[i];if(controlled(actor))combat_executor_.update_weapon_attack(actor,dt,step_speeds_[i]);}
        combat_executor_.advance_arrows(dt);
    }
    {Profiler::Scope timer(profiler_,Profiler::world);world_system_.advance_cooldowns(dt,environment_.plant_growth_multiplier);world_system_.update_ecology();}
    {Profiler::Scope timer(profiler_,Profiler::npc);update_npcs(dt);}
    {Profiler::Scope timer(profiler_,Profiler::action);
        for(auto& actor:actors_)if(controlled(actor))combat_executor_.finish_weapon_attack(actor,actor.pending_item!=0);
    }
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(action==actor_switch_command)return NAUTILUS_INVALID_ARGUMENT;
    return ActorInputController::submit(actors_.player(),walk,steer,flags,action,locked_id);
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
