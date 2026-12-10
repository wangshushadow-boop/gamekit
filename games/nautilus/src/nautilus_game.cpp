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
Game::Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,const PlanetGeneration& generation)
    :config_(load_config(root/"world.yaml",generation.world)),scheduler_(load_performance_config(root/"templates/performance.yaml")),significance_(load_lod_config(root/"templates/lod.yaml")),group_rules_(load_group_rules(root/"templates/action/groups.yaml")),planet_(root,style,seed,config_.radius,generation.terrain),combat_system_(seed),action_system_(config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,spatial_system_,load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),action_effects()),player_id_(player_id),planet_id_(planet_id),environment_system_(root,style,planet_.seed(),planet_id_,scheduler_){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    actor_lifecycle_.register_templates(root);
    inventory_system_.load_templates(root);
    ability_system_.load(root);
    weapon_system_.load(root,ability_system_,inventory_system_.catalog());
    combat_executor_.load_geometry(root);
    player_assets_.validate_catalog();
    economy_system_.initialize(root,config_);
    inventory_system_.create_merchant();
    combat_system_.load_rules(root);
    npc_system_.load_rules(root);
    actor_lifecycle_.initialize_actors();
    actors_.player().player_id=player_id_;
    world_system_.set_owner(player_id_);
    world_system_.initialize();actor_lifecycle_.spawn_wildlife();actor_lifecycle_.spawn_combatants(root,generation.actors);
    world_system_.rebuild_spatial();world_system_.refresh_obstacles();
    for(auto& actor:actors_)actor.state.configure(group_rules_);
    step_speeds_.resize(actors_.size());
}
void Game::grant_starter_items(){
    require(player_assets_.grant_starter_items(actors_.player().id),"初始物资发放失败");
}
ActionEffects Game::action_effects() noexcept{
    return {this,
        [](void* u,const AbilityEffect& effect){static_cast<Game*>(u)->combat_executor_.execute_effect(effect);},
        [](void* u,const ActorCommand& command){static_cast<Game*>(u)->dispatch_world_command(command);},
        [](void* u,uint32_t message){static_cast<Game*>(u)->say(message);}};
}
void Game::dispatch_world_command(const ActorCommand& action){
    const auto index=actors_.index_of(action.actor_id);
    if(!index||!actors_[*index].session)return;
    auto& player=actors_[*index];
    if(action.kind>=NAUTILUS_QUICKSLOT_1&&action.kind<=NAUTILUS_QUICKSLOT_4){player_assets_.select_quickslot(player,action.kind-NAUTILUS_QUICKSLOT_1);return;}
    switch(action.kind){
        case NAUTILUS_INTERACT:world_system_.interact(player);break;case NAUTILUS_PLANT:world_system_.plant(player);break;
        case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:
            if(*index==0)player_assets_.trade(action.kind,world_system_.near_shop(player));
            else if(world_system_.near_shop(player)){
                for(const auto& member:members_)if(member.index==*index)
                    economy_system_.trade_guest(inventory_system_,player.id,member.wallet,action.kind);
            }
            break;
        case NAUTILUS_EQUIP_TOOL:if(*index==0)player_assets_.equip_tool();break;case NAUTILUS_EQUIP_BASIC_TOOL:if(*index==0)player_assets_.equip_tool(false);break;
        case NAUTILUS_CRAFT_BENCH:world_system_.craft(player,NAUTILUS_BENCH);break;case NAUTILUS_CRAFT_CABIN:world_system_.craft(player,NAUTILUS_CABIN);break;
        case NAUTILUS_PLACE_BENCH:world_system_.place_building(player,NAUTILUS_BENCH);break;case NAUTILUS_PLACE_CABIN:world_system_.place_building(player,NAUTILUS_CABIN);break;
        case NAUTILUS_REMOVE_BUILDING:world_system_.remove_building(player);break;default:break;
    }
}
// 组合根只接线跨系统效果，不在 NPC 中暴露 Game 的私有状态。
NpcEffects Game::npc_effects() noexcept{
    return {this,
        [](void* u,ActorRuntime& actor,double dt){return static_cast<Game*>(u)->combat_executor_.advance_ability(actor,dt);},
        [](void* user,size_t index){static_cast<Game*>(user)->actor_lifecycle_.respawn(index);},
        [](void* user,uint32_t message){static_cast<Game*>(user)->say(message);},
        [](void* user,ActorId id)noexcept{
            const auto& g=*static_cast<Game*>(user);
            const auto& c=g.combat_state();
            return id==g.focus_actor_||id==c.melee_target_.value_or(0)||id==c.attack_press_target_||g.combat_executor_.arrow_count()!=0;
        },
        [](void* u,const AbilityRequest& request){return static_cast<Game*>(u)->action_system_.request_ability(request);},
        [](void* u,ActorId source,ActorId target){return static_cast<Game*>(u)->action_system_.can_attack(source,target);},
        [](void* u,const ActorRuntime& a,uint64_t item){return static_cast<Game*>(u)->action_system_.ability_options(a,item);},
        [](void* u,const ActorRuntime& a)noexcept{return static_cast<Game*>(u)->action_system_.execution(a);},
        [](void* u,const ActorRuntime& a)noexcept{return static_cast<Game*>(u)->action_system_.threat_range(a);}};
}
void Game::prepare(ActorId source,ActorId target){
    npc_system_.prepare(AIController::attack(source,target),npc_effects());
}
NpcStep Game::npc_step(){
    double critical=std::max({config_.reach,config_.melee_assist_range_m,config_.beast_alert_range_m});
    critical=std::max(critical,weapon_system_.max_range());
    return {actors_,characters_,config_,scheduler_,significance_,ability_system_,action_system_.status_rules(),
        spatial_system_,movement_system_,profiler_,world_system_.bushes(),environment_system_.frame(),tick_,world_system_.friendship(),critical+2,npc_effects()};
}
void Game::update_npcs(double dt){auto step=npc_step();npc_system_.update(step,dt);}
CombatEffects Game::combat_effects() noexcept{
    return {this,
        [](void* u,size_t index){static_cast<Game*>(u)->actor_lifecycle_.respawn(index);},
        [](void* u,ActorId from,ActorId to){static_cast<Game*>(u)->prepare(from,to);},
        [](void* u,uint32_t message){static_cast<Game*>(u)->say(message);},
        [](void* u,const ActorRuntime& actor,const nautilus_resource& resource){return static_cast<Game*>(u)->world_system_.can_gather_resource(actor,resource);},
        [](void* u,const ActorRuntime& actor,size_t index){static_cast<Game*>(u)->world_system_.collect_resource(actor,index);}};
}
void Game::step(double dt){
    ++tick_;
    {Profiler::Scope timer(profiler_,Profiler::world);set_time(environment_system_.tick()+1);}
    const auto controlled=[](const ActorRuntime& a){return a.present()&&a.control&&a.combat&&a.mode!=NAUTILUS_REST;};
    // 同一步的指令和命中按相同顺序结算。轮换在线玩家所在的槽位，NPC 顺序不变。
    online_slots_.clear();
    for(const auto& member:members_)if(actors_[member.index].session)online_slots_.push_back(member.index);
    const size_t count=online_slots_.size();
    auto ordered=[&](size_t slot){
        if(count<2||!actors_[slot].session)return slot;
        const auto pos=std::lower_bound(online_slots_.begin(),online_slots_.end(),slot)-online_slots_.begin();
        return online_slots_[(pos+(tick_-1)%count)%count];
    };
    // 控制者只产生意图；同一固定步阶段对所有武器角色执行，不再分别推进玩家与 NPC。
    {Profiler::Scope timer(profiler_,Profiler::npc);auto step=npc_step();npc_system_.collect_weapon_intents(step);}
    {Profiler::Scope timer(profiler_,Profiler::action);
        for(size_t slot=0;slot<actors_.size();++slot){
            auto& actor=actors_[ordered(slot)];
            if(!controlled(actor))continue;
            action_system_.tick_actor_status(actor,dt);
            action_system_.process_action_requests(actor,dt);
            action_system_.update_switch(actor,dt);
        }
    }
    {Profiler::Scope timer(profiler_,Profiler::spatial);world_system_.refresh_obstacles();}
    {Profiler::Scope timer(profiler_,Profiler::movement);
        for(size_t i=0;i<actors_.size();++i){auto& actor=actors_[i];if(controlled(actor))
            step_speeds_[i]=movement_system_.update_actor(actor,dt,action_system_,action_system_.has_projectile(action_system_.movement_attack_gear(actor)));}
    }
    {Profiler::Scope timer(profiler_,Profiler::combat);
        for(size_t slot=0;slot<actors_.size();++slot){
            const size_t i=ordered(slot);
            if(controlled(actors_[i]))combat_executor_.advance_ability(actors_[i],dt,step_speeds_[i]);
        }
        combat_executor_.advance_arrows(dt);
    }
    {Profiler::Scope timer(profiler_,Profiler::world);world_system_.advance_cooldowns(dt,environment_system_.frame().plant_growth_multiplier);world_system_.update_ecology();}
    {Profiler::Scope timer(profiler_,Profiler::npc);update_npcs(dt);}
    {Profiler::Scope timer(profiler_,Profiler::action);
        for(auto& actor:actors_)if(controlled(actor))action_system_.finish_ability(actor);
    }
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(!primary_session())return NAUTILUS_DENIED;
    if(action==actor_switch_command||action==actor_cancel_ability_command)return NAUTILUS_INVALID_ARGUMENT;
    return ActorInputController::submit(actors_.player(),walk,steer,flags,action,locked_id);
}
void Game::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    PlayerController::set_motion(actors_.player(),movement,facing,action);
}
uint32_t Game::update(double elapsed_ms){
    if(std::none_of(members_.begin(),members_.end(),[&](const Member& m){return actors_[m.index].session!=0;}))return 0;
    profiler_.begin(elapsed_ms);npc_system_.begin_frame();
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step(motion_step_s);
    profiler_.end(steps,clock_.backlog(),clock_.dropped());
    return steps;
}
void Game::pause(){
    if(!multiplayer())clock_.reset();
    action_system_.pause(player_actor());
}
}
