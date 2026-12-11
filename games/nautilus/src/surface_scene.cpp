#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/surface_scene.hpp"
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
std::shared_ptr<CharacterDomain> require_domain(std::shared_ptr<CharacterDomain> domain){
    if(!domain)throw std::invalid_argument("场景必须使用已装配的角色域");
    return domain;
}
}
SurfaceScene::SurfaceScene(const std::filesystem::path& root,uint32_t seed,uint64_t planet_id,uint32_t style,const PlanetGeneration& generation,std::shared_ptr<CharacterDomain> domain)
    :SceneRuntime(SceneKind::surface),generation_(generation),config_(load_config(root/"world.yaml",generation.world)),scheduler_(load_performance_config(root/"templates/performance.yaml")),significance_(load_lod_config(root/"templates/lod.yaml")),group_rules_(load_group_rules(root/"templates/action/groups.yaml")),planet_(root,style,seed,config_.radius,generation.terrain),domain_(require_domain(std::move(domain))),characters_(domain_->characters()),combat_system_(seed),action_system_(config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),action_effects(),surface_spatial_rules(config_.radius)),planet_id_(planet_id),environment_system_(root,style,planet_.seed(),planet_id_,scheduler_){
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
SurfaceScene::~SurfaceScene(){release_scene_actors();}
void SurfaceScene::release_scene_actors() noexcept{
    // 驻留目录由宿主提交。运行实例回收不改变持久角色或私人资产。
    for(const auto& actor:actors_)if(!actor.character)try{
        inventory_system_.release_actor(actor.id);characters_.destroy(actor.id);
    }catch(...){}
}
ActionEffects SurfaceScene::action_effects() noexcept{
    return {this,
        [](void* u,ActorId source,size_t resource){
            auto& g=*static_cast<SurfaceScene*>(u);
            if(const auto i=g.actors_.index_of(source))g.world_system_.collect_resource(g.actors_[*i],resource);
        },
        [](void* u,const ActorCommand& command){static_cast<SurfaceScene*>(u)->dispatch_world_command(command);},
        [](void* u,uint32_t message){static_cast<SurfaceScene*>(u)->say(message);}};
}
void SurfaceScene::dispatch_world_command(const ActorCommand& action){
    const auto index=actors_.index_of(action.actor_id);
    if(!index)return;
    auto& player=actors_[*index];
    switch(action.kind){
        case NAUTILUS_INTERACT:world_system_.interact(player);break;case NAUTILUS_PLANT:world_system_.plant(player);break;
        case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:
            if(!world_system_.near_shop(player)){say(NAUTILUS_SHOP_FAR);break;}
            if(player.wallet_id())say(economy_system_.trade_actor(inventory_system_,player.id,player.wallet_id(),action.kind));
            break;
        case NAUTILUS_EQUIP_TOOL:player_assets_.equip_tool(player);break;case NAUTILUS_EQUIP_BASIC_TOOL:player_assets_.equip_tool(player,false);break;
        case NAUTILUS_CRAFT_BENCH:world_system_.craft(player,NAUTILUS_BENCH);break;case NAUTILUS_CRAFT_CABIN:world_system_.craft(player,NAUTILUS_CABIN);break;
        case NAUTILUS_PLACE_BENCH:world_system_.place_building(player,NAUTILUS_BENCH);break;case NAUTILUS_PLACE_CABIN:world_system_.place_building(player,NAUTILUS_CABIN);break;
        case NAUTILUS_REMOVE_BUILDING:world_system_.remove_building(player);break;default:break;
    }
}
// 组合根只接线跨系统效果，不在 NPC 中暴露 SurfaceScene 的私有状态。
NpcEffects SurfaceScene::npc_effects() noexcept{
    return {this,
        [](void* user,ActorId id)noexcept{
            const auto& g=*static_cast<SurfaceScene*>(user);
            if(id==g.focus_actor_||g.combat_executor_.arrow_count()!=0)return true;
            for(const auto& actor:g.actors_)if(actor.player_controlled()&&actor.combat&&
                (id==actor.combat->melee_target_.value_or(0)||id==actor.combat->attack_press_target_))return true;
            return false;
        },
        [](void* u,const AbilityRequest& request){return bool(static_cast<SurfaceScene*>(u)->action_system_.request_ability(request));},
        [](void* u,ActorId source,ActorId target){return static_cast<SurfaceScene*>(u)->action_system_.can_attack(source,target);},
        [](void* u,const ActorRuntime& a,uint64_t item){return static_cast<SurfaceScene*>(u)->action_system_.ability_options(a,item);},
        [](void* u,const ActorRuntime& a)noexcept{return static_cast<SurfaceScene*>(u)->action_system_.execution(a);},
        [](void* u,const ActorRuntime& a)noexcept{return static_cast<SurfaceScene*>(u)->action_system_.threat_range(a);}};
}
void SurfaceScene::prepare(ActorId source,ActorId target){
    if(action_system_.submit_ability(AIController::attack(source,target))){
        if(const auto i=actors_.index_of(source);i&&actors_[*i].ai_controlled()){
            auto& actor=actors_[*i];actor.set_mode(NAUTILUS_CHASE);actor.target_id=target;
        }
    }
}
NpcStep SurfaceScene::npc_step(){
    double critical=std::max({config_.reach,config_.melee_assist_range_m,config_.beast_alert_range_m});
    critical=std::max(critical,weapon_system_.max_range());
    return {actors_,characters_,config_,scheduler_,significance_,ability_system_,action_system_.status_rules(),
        spatial_system_,movement_system_,profiler_,world_system_.bushes(),environment_system_.frame(),tick_,world_system_.friendship(),critical+2,npc_effects()};
}
void SurfaceScene::collect_lightweight_intents(double dt){auto step=npc_step();npc_system_.collect_lightweight_intents(step,dt);}
CombatEffects SurfaceScene::combat_effects() noexcept{
    return {this,
        [](void* u,size_t index){static_cast<SurfaceScene*>(u)->actor_lifecycle_.respawn(index);},
        [](void* u,ActorId from,ActorId to){static_cast<SurfaceScene*>(u)->prepare(from,to);},
        [](void* u,uint32_t message){static_cast<SurfaceScene*>(u)->say(message);},
        [](void* u,const ActorRuntime& actor,const nautilus_resource& resource){return static_cast<SurfaceScene*>(u)->world_system_.can_gather_resource(actor,resource);},
        [](void* u,const ActorRuntime& actor,size_t index){static_cast<SurfaceScene*>(u)->world_system_.collect_resource(actor,index);}};
}
void SurfaceScene::step(){
    ++tick_;
    {Profiler::Scope timer(profiler_,Profiler::world);set_time(environment_system_.tick()+1);}
    // 组合根只提供全局时钟、输入来源、角色顺序和世界屏障。
    online_slots_.clear();
    for(size_t i=0;i<actors_.size();++i)if(actors_[i].player_controlled())online_slots_.push_back(i);
    {Profiler::Scope timer(profiler_,Profiler::npc);auto step=npc_step();npc_system_.collect_weapon_intents(step);}
    const ActorSimulationPorts ports{movement_system_.simulation_port(),combat_executor_.world_query(),combat_executor_.effect_port(),this,
        [](void* u,size_t slot){
            const auto& g=*static_cast<SurfaceScene*>(u);
            const size_t count=g.online_slots_.size();
            if(count<2||!g.actors_[slot].player_controlled())return slot;
            const auto pos=std::lower_bound(g.online_slots_.begin(),g.online_slots_.end(),slot)-g.online_slots_.begin();
            return g.online_slots_[(pos+(g.tick_-1)%count)%count];
        },
        [](void* u){static_cast<SurfaceScene*>(u)->world_system_.refresh_obstacles();},
        [](void* u,double dt){static_cast<SurfaceScene*>(u)->combat_executor_.advance_arrows(dt);},
        [](void* u,double dt){
            auto& g=*static_cast<SurfaceScene*>(u);
            {Profiler::Scope timer(g.profiler_,Profiler::world);
                g.world_system_.advance_cooldowns(dt,g.environment_system_.frame().plant_growth_multiplier);
                g.world_system_.update_ecology();}
        },
        [](void* u,double dt){static_cast<SurfaceScene*>(u)->collect_lightweight_intents(dt);},
        [](void* u,ActorRuntime& actor){
            auto& g=*static_cast<SurfaceScene*>(u);
            if(const auto slot=g.actors_.index_of(actor.id))g.actor_lifecycle_.respawn(*slot);
        }
    };
    actor_simulation_.step(std::span<ActorRuntime>(actors_.begin(),actors_.end()),action_system_,ports,&profiler_);
}
nautilus_error SurfaceScene::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(!primary_session())return NAUTILUS_DENIED;
    if(action==actor_switch_command||action==actor_cancel_ability_command)return NAUTILUS_INVALID_ARGUMENT;
    return ActorInputController::submit(player_actor(),walk,steer,flags,action,locked_id);
}
void SurfaceScene::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    PlayerController::set_motion(player_actor(),movement,facing,action);
}
void SurfaceScene::advance(const SceneFrame& frame){
    profiler_.begin(frame.input_ms);npc_system_.begin_frame();
    for(uint32_t i=0;i<frame.steps;++i)step();
    profiler_.end(frame.steps,frame.backlog_ms,frame.dropped_ms);
}
void SurfaceScene::pause(){
    if(local_session_)action_system_.pause(player_actor());
}
}
