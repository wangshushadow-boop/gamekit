#include "nautilus/actor/planet_collision_scene.hpp"
#include "nautilus/actor/native_prediction.hpp"
#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <memory>
#include <limits>

using namespace nautilus;
namespace {
// 使用现有 YAML 加载器构造独立不可变规则包；不会运行本地 Game 或复制玩法规则。
struct PredictionRules {
    Config config;
    AbilitySystem abilities;
    WeaponSystem weapons;
    CombatGeometry geometry;
    ActionPolicies policies;
    StatusRules status;
    GroupRules groups;
    uint64_t revision=0;
    explicit PredictionRules(ActorSimulationRules r)
        :config(r.config),abilities(r.abilities),weapons(r.weapons),geometry(r.geometry),
         policies(r.policies),status(r.status),groups(r.groups){}
    PredictionRules(const std::filesystem::path& root,double radius,uint64_t version)
        :config(load_config(root/"world.yaml")),geometry(CombatGeometry::load(root)),
         policies(load_action_policies(root/"templates/action/policies.yaml")),
         status(load_status_rules(root/"templates/status/effects.yaml")),
         groups(load_group_rules(root/"templates/action/groups.yaml")),revision(version){
        config.radius=radius; // 星球创建期半径来自权威地图，不取客户端默认星球。
        abilities.load(root);weapons.load(root,abilities,GearCatalog::load(root));
    }
    ActorSimulationRules view()const noexcept{return {config,weapons,abilities,geometry,policies,status,groups};}
};
// 局部角色只持有自身已知事实。无真实 CharacterManager、InventorySystem 或世界效果对象。
class NativeActorPrediction {
public:
    ActorSimulationRules rules;
    ActorRegistry actors{1};
    ActionActorFacts facts;
    std::array<uint64_t,NAUTILUS_SLOT_COUNT> worn_items;
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_gears;
    std::vector<ActorItemFact> items;
    ActionSystem actions;

    NativeActorPrediction(ActorSimulationRules r,ActorSimulationState snapshot)
        :rules(r),facts(std::move(snapshot.facts)),worn_items(snapshot.worn_items),worn_gears(snapshot.worn_gears),
         items(std::move(snapshot.items)),
         actions(rules.config,actors,access(),rules.weapons,rules.abilities,rules.policies,rules.status,
            {nullptr,[](void*,const AbilityEffect&){},[](void*,const ActorCommand&){},[](void*,uint32_t){}}){
        actors.assign_id(0,snapshot.actor.id);actors.player()=std::move(snapshot.actor);
    }
    ActorRuntime& actor()noexcept{return actors.player();}
    const ActorRuntime& actor()const noexcept{return actors.player();}
    ActionAccess access(){
        return {
            [this](ActorId id)->std::optional<ActionActorFacts>{if(id==actor().id)return facts;return {};},
            [this](ActorId id,float delta){
                if(id!=actor().id||!facts.alive)return false;
                facts.stamina=std::clamp(facts.stamina+delta,0.f,facts.max_stamina);return true;
            },
            [this](ActorId id,uint32_t slot){return id==actor().id&&slot<worn_gears.size()?worn_gears[slot]:0u;},
            [this](ActorId id,uint32_t slot){return id==actor().id&&slot<worn_items.size()?worn_items[slot]:uint64_t{0};},
            [this](ActorId id,uint64_t item){
                if(id!=actor().id||!item)return 0u;
                const auto row=std::find_if(items.begin(),items.end(),[&](const auto& x){return x.id==item;});
                return row==items.end()?0u:row->gear;
            },
            [this](uint32_t gear){
                const auto row=std::find_if(items.begin(),items.end(),[&](const auto& x){return x.gear==gear+1;});
                return static_cast<gamekit::equipment::Slot>(row==items.end()?uint32_t(NAUTILUS_SLOT_COUNT):row->slot);
            },
            // 换装真正提交、选敌、发射投射物及采集效果只由权威执行。
            [](ActorId,uint64_t,int32_t)->nautilus_error{return NAUTILUS_NOT_READY;},
            [](Vec3,Vec3){return false;}
        };
    }
};
}
struct nautilus_motion_scene {
    double radius,gravity;
    PlanetCollisionScene collision;
    std::vector<nautilus_motion_collider> actors;
    std::unique_ptr<PredictionRules> rules;
    std::unique_ptr<NativeActorPrediction> prediction;
    nautilus_motion_scene(double r,double g,std::span<const nautilus_terrain_sample> samples,uint32_t capacity)
        :radius(r),gravity(g),collision(r,samples,capacity){}
};
namespace {
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool positive(double x){return std::isfinite(x)&&x>0;}
bool obstacle(const nautilus_motion_obstacle& v){return valid_unit(v.p)&&positive(v.radius);}
bool collider(const nautilus_motion_collider& v){return finite(v.base)&&valid_unit(v.up)&&positive(v.radius)&&positive(v.height);}
template<class T,class Check>bool valid_rows(const T* rows,uint32_t n,Check check){
    return n==0||(rows&&std::all_of(rows,rows+n,check));
}
}

nautilus_error nautilus::restore_actor_prediction(nautilus_motion_scene* scene,const Game& game,std::string_view text){
    if(!scene)return NAUTILUS_INVALID_ARGUMENT;
    try{
        // 测试也从真实权威配置复制独立规则，随后使用正式 C ABI 恢复角色。
        scene->prediction.reset();
        scene->rules=std::make_unique<PredictionRules>(game.actor_simulation_rules());
        if(std::abs(scene->radius-scene->rules->config.radius)>1e-6)return NAUTILUS_CONFIG_ERROR;
        scene->rules->revision=1;
        return nautilus_motion_scene_restore_actor(scene,1,std::string(text).c_str());
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}

extern "C" {
uint32_t nautilus_motion_available(void){return 1;}
double nautilus_motion_step_seconds(void){return motion_step_s;}
nautilus_error nautilus_motion_scene_create(double radius,double gravity,
    const nautilus_terrain_sample* terrain,uint32_t count,
    const nautilus_motion_obstacle* scenery,uint32_t ns,
    const nautilus_motion_obstacle* resources,uint32_t nr,nautilus_motion_scene** out){
    if(!out)return NAUTILUS_INVALID_ARGUMENT;
    *out=nullptr;
    if(!positive(radius)||!positive(gravity)||count!=NAUTILUS_TERRAIN_WIDTH*NAUTILUS_TERRAIN_HEIGHT||
       !valid_rows(terrain,count,[](const auto& s){return std::isfinite(s.height_m);})||
       ns>100000||nr>100000||!valid_rows(scenery,ns,obstacle)||!valid_rows(resources,nr,obstacle))return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto s=std::make_unique<nautilus_motion_scene>(radius,gravity,std::span<const nautilus_terrain_sample>(terrain,count),ns+nr+4096);
        for(uint32_t i=0;i<ns;++i)s->collision.add_scenery(scenery[i]);
        for(uint32_t i=0;i<nr;++i)s->collision.add_resource(resources[i]);
        s->collision.optimize();
        *out=s.release();return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
void nautilus_motion_scene_destroy(nautilus_motion_scene* s){delete s;}
nautilus_error nautilus_motion_scene_gravity(nautilus_motion_scene* s,double gravity){
    if(!s||!positive(gravity))return NAUTILUS_INVALID_ARGUMENT;
    s->gravity=gravity;return NAUTILUS_OK;
}
nautilus_error nautilus_motion_scene_buildings(nautilus_motion_scene* s,const nautilus_motion_obstacle* rows,uint32_t count){
    if(!s||count>128||!valid_rows(rows,count,obstacle))return NAUTILUS_INVALID_ARGUMENT;
    try{s->collision.buildings({rows,count});return NAUTILUS_OK;}catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actors(nautilus_motion_scene* s,const nautilus_motion_collider* rows,uint32_t count){
    if(!s||count>2048||!valid_rows(rows,count,collider))return NAUTILUS_INVALID_ARGUMENT;
    try{if(count)s->actors.assign(rows,rows+count);else s->actors.clear();return NAUTILUS_OK;}catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_load_rules(nautilus_motion_scene* scene,const char* root,uint64_t revision){
    if(!scene||!root||!revision)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto next=std::make_unique<PredictionRules>(std::filesystem::u8path(root),scene->radius,revision);
        scene->prediction.reset();
        scene->gravity=next->config.gravity;
        scene->rules=std::move(next);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_motion_scene_restore_actor(nautilus_motion_scene* scene,uint64_t revision,const char* snapshot){
    if(!scene||!scene->rules||scene->rules->revision!=revision||!snapshot)return NAUTILUS_CONFIG_ERROR;
    try{
        const auto rules=scene->rules->view();
        auto state=decode_actor_simulation(snapshot,rules);
        if(!state)return NAUTILUS_CONFIG_ERROR;
        scene->prediction=std::make_unique<NativeActorPrediction>(rules,std::move(*state));
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
void nautilus_motion_scene_clear_actor(nautilus_motion_scene* scene){
    if(scene)scene->prediction.reset();
}
nautilus_error nautilus_motion_scene_actor_input(nautilus_motion_scene* scene,Vec3 movement,Vec3 facing,
    uint32_t flags,uint32_t command,uint64_t target,uint64_t item,uint32_t update_continuous){
    if(!scene||!scene->prediction||flags>63||!valid_input_direction(movement)||!valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;auto& actor=p.actor();
        if(item){p.actions.request_switch(actor,item);return NAUTILUS_OK;}
        if(command==actor_cancel_ability_command)
            return ActorInputController::submit(actor,0,0,0,actor_cancel_ability_command,0);
        if(command>=actor_move_command)return NAUTILUS_INVALID_ARGUMENT;
        // 显式目标缺少完整可见事实时不假定准入成功；权威快照到达后恢复该动作。
        // 仍提交持续运动和姿态输入，避免预测动作拒绝污染后续按键。
        if(target&&target!=UINT64_MAX&&target!=actor.id&&decode_ability_request({command,target,{},actor.id})){
            if(!update_continuous)return NAUTILUS_OK;
            command=0;target=0;
        }
        return ActorInputController::submit_motion(actor,movement,facing,flags,command,target,bool(update_continuous));
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_frame(nautilus_motion_scene* scene,nautilus_motion_state* motion,nautilus_actor_combat_frame* frame){
    if(!scene||!scene->prediction||!motion||!frame)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;const auto& actor=p.actor();
        *motion=capture_motion_state(actor);
        const auto foot=scale(actor.pose.p,scene->radius+scene->collision.height(actor.pose.p)+actor.height_+actor.support_offset_m);
        *frame=sample_actor_combat(actor,p.actions,p.rules.weapons,p.rules.geometry,foot);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_step(nautilus_motion_scene* scene,double radius,double height,
    nautilus_motion_state* motion,nautilus_actor_combat_frame* frame){
    if(!scene||!scene->prediction||!motion||!frame||!positive(radius)||!positive(height))return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;auto& a=p.actor();
        if(p.facts.alive&&a.mode!=NAUTILUS_REST){
            constexpr double dt=motion_step_s;
            p.actions.begin_actor_step(a,dt);
            const auto intent=p.actions.prepare_motion(a,dt,p.facts.movement_speed_mps,scene->collision.surface(a.pose.p),
                p.actions.has_projectile(p.actions.movement_attack_gear(a)));
            step_actor_physical(a,p.actions,intent,dt,
                [&](Pose direction,double speed){
                    return motion_ground_speed(direction,speed,scene->radius,scene->gravity,[&](Vec3 up){return scene->collision.height(up);});
                },
                [&](Vec3 delta,double seconds){
                    scene->collision.step(a,a.control->air_jump_ready_,radius,height,delta,seconds,true,scene->gravity,scene->actors);
                });
            // 自动接敌及隐藏目标由服务端确定；等待已知接敌完成，不复制选敌/伤害逻辑。
            p.actions.advance_weapon(a,dt,a.combat->melee_step_m_>0);
            p.actions.finish_ability(a);
        }
        return nautilus_motion_scene_actor_frame(scene,motion,frame);
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
}
