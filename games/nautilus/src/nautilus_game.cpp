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
Game::Game(SceneInit,const std::filesystem::path& root,uint32_t seed,uint64_t planet_id,uint32_t style,const PlanetGeneration& generation,std::shared_ptr<CharacterDomain> domain)
    :config_(load_config(root/"world.yaml",generation.world)),scheduler_(load_performance_config(root/"templates/performance.yaml")),significance_(load_lod_config(root/"templates/lod.yaml")),group_rules_(load_group_rules(root/"templates/action/groups.yaml")),planet_(root,style,seed,config_.radius,generation.terrain),domain_(domain?std::move(domain):std::make_shared<CharacterDomain>(root,generation.world)),characters_(domain_->characters()),combat_system_(seed),action_system_(config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),action_effects()),planet_id_(planet_id),environment_system_(root,style,planet_.seed(),planet_id_,scheduler_){
    set_time(0);
    require(planet_id_,"scene identity");
    ability_system_.load(root);
    weapon_system_.load(root,ability_system_,inventory_system_.catalog());
    combat_executor_.load_geometry(root);
    action_system_.set_world_query(combat_executor_.world_query());
    player_assets_.validate_catalog();
    economy_system_.initialize(root,config_);
    inventory_system_.create_merchant();
    combat_system_.load_rules(root);
    npc_system_.load_rules(root);
    world_system_.initialize();
    try{
        actor_lifecycle_.initialize_actors();actor_lifecycle_.spawn_wildlife();actor_lifecycle_.spawn_combatants(root,generation.actors);
        world_system_.rebuild_spatial();world_system_.refresh_obstacles();
        for(auto& actor:actors_)actor.state.configure(group_rules_);
    }catch(...){release_scene_actors();throw;}
}
Game::Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,const PlanetGeneration& generation)
    :Game(SceneInit{},root,seed,planet_id,style,generation){
    const auto session=join_member(player_id,nullptr,false);
    require(session!=0,"initialize local player");
    bind_local(session);
    set_planet_owner(player_id);
}
Game::~Game(){release_scene_actors();}
void Game::release_scene_actors() noexcept{
    // 玩家资产由角色域管理。场景回收只负责自己生成的 NPC，不能级联销毁玩家。
    for(const auto& actor:actors_)if(!actor.player_id)try{
        inventory_system_.release_actor(actor.id);characters_.destroy(actor.id);
    }catch(...){}
}
void Game::grant_starter_items(){
    require(domain_->grant_starter_items(player_actor().id),"初始物资发放失败");
}
ActionEffects Game::action_effects() noexcept{
    return {this,
        [](void* u,ActorId source,size_t resource){
            auto& g=*static_cast<Game*>(u);
            if(const auto i=g.actors_.index_of(source))g.world_system_.collect_resource(g.actors_[*i],resource);
        },
        [](void* u,const ActorCommand& command){static_cast<Game*>(u)->dispatch_world_command(command);},
        [](void* u,uint32_t message){static_cast<Game*>(u)->say(message);}};
}
void Game::dispatch_world_command(const ActorCommand& action){
    const auto index=actors_.index_of(action.actor_id);
    if(!index||!actors_[*index].session)return;
    auto& player=actors_[*index];
    switch(action.kind){
        case NAUTILUS_INTERACT:world_system_.interact(player);break;case NAUTILUS_PLANT:world_system_.plant(player);break;
        case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:
            if(!world_system_.near_shop(player)){say(NAUTILUS_SHOP_FAR);break;}
            if(const auto member=session_members_.find(player.session);member!=session_members_.end())
                say(economy_system_.trade_actor(inventory_system_,player.id,player.wallet_id,action.kind));
            break;
        case NAUTILUS_EQUIP_TOOL:player_assets_.equip_tool(player);break;case NAUTILUS_EQUIP_BASIC_TOOL:player_assets_.equip_tool(player,false);break;
        case NAUTILUS_CRAFT_BENCH:world_system_.craft(player,NAUTILUS_BENCH);break;case NAUTILUS_CRAFT_CABIN:world_system_.craft(player,NAUTILUS_CABIN);break;
        case NAUTILUS_PLACE_BENCH:world_system_.place_building(player,NAUTILUS_BENCH);break;case NAUTILUS_PLACE_CABIN:world_system_.place_building(player,NAUTILUS_CABIN);break;
        case NAUTILUS_REMOVE_BUILDING:world_system_.remove_building(player);break;default:break;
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
            if(id==g.focus_actor_||g.combat_executor_.arrow_count()!=0)return true;
            for(const auto& actor:g.actors_)if(actor.session&&actor.combat&&
                (id==actor.combat->melee_target_.value_or(0)||id==actor.combat->attack_press_target_))return true;
            return false;
        },
        [](void* u,const AbilityRequest& request){return bool(static_cast<Game*>(u)->action_system_.request_ability(request));},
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
void Game::step(){
    ++tick_;
    {Profiler::Scope timer(profiler_,Profiler::world);set_time(environment_system_.tick()+1);}
    // 组合根只提供全局时钟、输入来源、角色顺序和世界屏障。
    online_slots_.clear();
    for(const auto& member:members_)if(actors_[member.index].session)online_slots_.push_back(member.index);
    {Profiler::Scope timer(profiler_,Profiler::npc);auto step=npc_step();npc_system_.collect_weapon_intents(step);}
    const ActorSimulationPorts ports{movement_system_.simulation_port(),combat_executor_.world_query(),combat_executor_.effect_port(),this,
        [](void* u,size_t slot){
            const auto& g=*static_cast<Game*>(u);
            const size_t count=g.online_slots_.size();
            if(count<2||!g.actors_[slot].session)return slot;
            const auto pos=std::lower_bound(g.online_slots_.begin(),g.online_slots_.end(),slot)-g.online_slots_.begin();
            return g.online_slots_[(pos+(g.tick_-1)%count)%count];
        },
        [](void* u){static_cast<Game*>(u)->world_system_.refresh_obstacles();},
        [](void* u,double dt){static_cast<Game*>(u)->combat_executor_.advance_arrows(dt);},
        [](void* u,double dt){
            auto& g=*static_cast<Game*>(u);
            {Profiler::Scope timer(g.profiler_,Profiler::world);
                g.world_system_.advance_cooldowns(dt,g.environment_system_.frame().plant_growth_multiplier);
                g.world_system_.update_ecology();}
            {Profiler::Scope timer(g.profiler_,Profiler::npc);g.update_npcs(dt);}
        }
    };
    actor_simulation_.step(std::span<ActorRuntime>(actors_.begin(),actors_.end()),action_system_,ports,&profiler_);
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(!primary_session())return NAUTILUS_DENIED;
    if(action==actor_switch_command||action==actor_cancel_ability_command)return NAUTILUS_INVALID_ARGUMENT;
    return ActorInputController::submit(player_actor(),walk,steer,flags,action,locked_id);
}
void Game::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    PlayerController::set_motion(player_actor(),movement,facing,action);
}
uint32_t Game::update(double elapsed_ms){
    profiler_.begin(elapsed_ms);npc_system_.begin_frame();
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step();
    profiler_.end(steps,clock_.backlog(),clock_.dropped());
    return steps;
}
void Game::pause(){
    if(!multiplayer())clock_.reset();
    if(local_session_)action_system_.pause(player_actor());
}
}
