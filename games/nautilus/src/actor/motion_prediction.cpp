#include "nautilus/actor/planet_collision_scene.hpp"
#include "nautilus/actor/actor_simulation.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <memory>
#include <limits>
#include <unordered_map>
#include <unordered_set>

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
    PlanetCollisionScene& collision;
    const std::vector<nautilus_motion_collider>& rows;
    const std::vector<nautilus_motion_obstacle>& resources;
    const std::vector<uint8_t>& cooldowns;
    std::unordered_map<ActorId,size_t> targets;
    ActionSystem actions;

    NativeActorPrediction(ActorSimulationRules r,ActorSimulationState snapshot,PlanetCollisionScene& world,
        const std::vector<nautilus_motion_collider>& visible_rows,const std::vector<nautilus_motion_obstacle>& resource_rows,
        const std::vector<uint8_t>& ready)
        :rules(r),collision(world),rows(visible_rows),resources(resource_rows),cooldowns(ready),
         actions(rules.config,actors,access(),rules.weapons,rules.abilities,rules.policies,rules.status,
            {this,[](void* u,const AbilityEffect& effect){static_cast<NativeActorPrediction*>(u)->on_effect(effect);},
             [](void*,const ActorCommand&){},[](void*,uint32_t){}}){
        restore(std::move(snapshot));
    }
    void restore(ActorSimulationState snapshot){
        facts=std::move(snapshot.facts);worn_items=snapshot.worn_items;worn_gears=snapshot.worn_gears;items=std::move(snapshot.items);
        if(actor().id==snapshot.actor.id)actor()=std::move(snapshot.actor);
        else{
            ActorRegistry next(1);next.assign_id(0,snapshot.actor.id);next.player()=std::move(snapshot.actor);
            actors=std::move(next);
        }
        sync_targets();
    }
    // 远端代理只含公开几何/敌对事实，无控制和战斗组件，不参加本机模拟。
    void sync_targets(){
        const auto self=actor().id;
        size_t count=1;
        bool same=true;
        for(const auto& row:rows)if(row.id&&row.id!=self){
            ++count;if(!actors.index_of(row.id))same=false;
        }
        const auto update=[&](ActorRuntime& remote,const nautilus_motion_collider& row){
            remote.id=row.id;remote.kind=row.kind;remote.mode=row.mode;
            remote.pose={row.up,toward(row.up,{0,0,-1})};
            remote.height_=std::max(0.,std::sqrt(dot(row.base,row.base))-rules.config.radius-collision.height(row.up));
        };
        if(same&&actors.size()==count){
            // UDP 位置更新通常不改变订阅成员；复用现有代理，只更新事实。
            targets.clear();
            for(size_t i=0;i<rows.size();++i){
                const auto& row=rows[i];if(!row.id||row.id==self)continue;
                update(actors[*actors.index_of(row.id)],row);targets.emplace(row.id,i);
            }
            return;
        }
        ActorRegistry next(1);next.assign_id(0,self);
        std::unordered_map<ActorId,size_t> indices;
        indices.reserve(count-1);
        for(size_t i=0;i<rows.size();++i){
            const auto& row=rows[i];if(!row.id||row.id==self)continue;
            ActorRuntime remote;update(remote,row);
            next.append(std::move(remote));indices.emplace(row.id,i);
        }
        next.player()=std::move(actor());actors=std::move(next);targets=std::move(indices);
    }
    const nautilus_motion_collider* row(ActorId id)const noexcept{
        const auto i=targets.find(id);return i==targets.end()?nullptr:&rows[i->second];
    }
    double foot_radius(const ActorRuntime& a)const noexcept{
        return actor_foot_radius(a,rules.config.radius,collision.height(a.pose.p));
    }
    std::optional<MotionTarget> target(const ActorRuntime& a,ActorId id)const{
        const auto* t=row(id);if(!t)return {};
        return MotionTarget{id,t->up,std::sqrt(dot(t->base,t->base)),
            t->attackable!=0&&t->mode!=NAUTILUS_REST,collision.visible(a.pose.p,t->up),t->kind};
    }
    void on_effect(const AbilityEffect& effect){
        if(effect.source!=actor().id)return;
        if(effect.kind==AbilityEffectKind::select_target)
            MotionController::select_target(actor(),effect.target,actions,world_query());
        else if(effect.kind==AbilityEffectKind::launch_projectile)
            claim_projectile(actor(),actions.execution(actor()),rules.weapons,world_query());
        // 世界资产及伤害没有预测写入端口。
    }
    double ray_distance(const ActorRuntime& a,Vec3 origin,Vec3 direction,double length)const{
        WorldRayTrace ray(origin,direction,length);
        for(const auto& row:rows){
            if(row.id==a.id||!row.attackable||row.mode==NAUTILUS_REST)continue;
            ray.actor(row.id,actor_hit_capsule(row.up,std::sqrt(dot(row.base,row.base)),rules.geometry.body(row.kind)));
        }
        collision.trace_static(ray,origin,direction);
        return ray.contact().distance;
    }
    ActorWorldQuery world_query()const noexcept{
        return {this,&rules.geometry,
            [](const void* u,const ActorRuntime& a){return static_cast<const NativeActorPrediction*>(u)->foot_radius(a);},
            [](const void* u,const ActorRuntime& a,ActorId id){return static_cast<const NativeActorPrediction*>(u)->target(a,id);},
            [](const void* u,Vec3 up,double range){
                const auto& p=*static_cast<const NativeActorPrediction*>(u);std::vector<ActorId> ids;
                for(const auto& row:p.rows)if(row.id&&angular(up,row.up)*p.rules.config.radius<=range)ids.push_back(row.id);
                return ids;
            },
            [](const void* u,size_t i)->std::optional<MotionResource>{
                const auto& p=*static_cast<const NativeActorPrediction*>(u);
                if(i>=p.resources.size()||i>=p.cooldowns.size())return {};
                const auto& row=p.resources[i];
                return MotionResource{row.p,p.rules.config.radius+p.collision.height(row.p),row.radius,row.kind,p.cooldowns[i]==0};
            },
            [](const void* u,Vec3 up,double range){
                const auto& p=*static_cast<const NativeActorPrediction*>(u);std::vector<size_t> out;
                for(size_t i=0;i<p.resources.size();++i)
                    if(angular(up,p.resources[i].p)*p.rules.config.radius<=range)out.push_back(i);
                return out;
            },
            [](const void* u,const ActorRuntime& a,Vec3 origin,Vec3 direction,double length){
                return static_cast<const NativeActorPrediction*>(u)->ray_distance(a,origin,direction,length);
            },
            true
        };
    }
    ActorEffectPort effect_port()noexcept{
        return {this,[](void* u,ActorRuntime& a,const AbilityTick& tick){
            auto& p=*static_cast<NativeActorPrediction*>(u);
            if(tick.active_window&&tick.serial==a.state.body().timeline.serial()&&tick.execution.kind==AbilityKind::projectile)
                claim_projectile(a,tick.execution,p.rules.weapons,p.world_query());
        }};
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
            // 换装真正提交及世界效果仍只由权威执行。
            [](ActorId,uint64_t,int32_t)->nautilus_error{return NAUTILUS_NOT_READY;},
            [this](ActorId source,ActorId target)->std::optional<bool>{
                if(source!=actor().id||!facts.alive)return false;
                const auto* t=row(target);
                if(!t)return std::nullopt;
                return t->attackable!=0&&t->mode!=NAUTILUS_REST;
            }
        };
    }
};
}
struct nautilus_motion_scene {
    double radius,gravity;
    PlanetCollisionScene collision;
    std::vector<nautilus_motion_collider> actors;
    std::vector<nautilus_motion_obstacle> resources;
    std::vector<uint8_t> cooldowns;
    std::unique_ptr<PredictionRules> rules;
    std::unique_ptr<NativeActorPrediction> prediction;
    ActorSimulation simulation;
    nautilus_motion_scene(double r,double g,std::span<const nautilus_terrain_sample> samples,uint32_t capacity)
        :radius(r),gravity(g),collision(r,samples,capacity){}
};
namespace {
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool positive(double x){return std::isfinite(x)&&x>0;}
bool obstacle(const nautilus_motion_obstacle& v){return valid_unit(v.p)&&positive(v.radius);}
bool collider(const nautilus_motion_collider& v){return finite(v.base)&&valid_unit(v.up)&&positive(v.radius)&&positive(v.height)&&v.kind<=NAUTILUS_BEAST&&v.mode<=NAUTILUS_RETURN&&v.attackable<=1;}
template<class T,class Check>bool valid_rows(const T* rows,uint32_t n,Check check){
    return n==0||(rows&&std::all_of(rows,rows+n,check));
}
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
        if(nr)s->resources.assign(resources,resources+nr);
        s->cooldowns.assign(nr,1); // 未收到同 tick 资源事实前不预测采集
        for(uint32_t i=0;i<nr;++i)s->collision.add_resource(resources[i]);
        s->collision.optimize();
        *out=s.release();return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
void nautilus_motion_scene_destroy(nautilus_motion_scene* s){delete s;}
nautilus_error nautilus_motion_scene_world(nautilus_motion_scene* s,const nautilus_motion_obstacle* buildings,uint32_t nb,
    const nautilus_motion_collider* rows,uint32_t count,const uint8_t* cooldowns,uint32_t nr){
    if(!s||nb>128||count>2048||nr!=s->resources.size()||!valid_rows(buildings,nb,obstacle)||
       !valid_rows(rows,count,collider)||!valid_rows(cooldowns,nr,[](uint8_t v){return v<=1;}))return NAUTILUS_INVALID_ARGUMENT;
    try{
        std::unordered_set<ActorId> ids;
        for(uint32_t i=0;i<count;++i)if(!rows[i].id||!ids.insert(rows[i].id).second)return NAUTILUS_INVALID_ARGUMENT;
        std::vector<nautilus_motion_collider> actors;
        std::vector<uint8_t> ready;
        if(count)actors.assign(rows,rows+count);
        if(nr)ready.assign(cooldowns,cooldowns+nr);
        s->collision.buildings({buildings,nb});s->actors=std::move(actors);s->cooldowns=std::move(ready);
        if(s->prediction)s->prediction->sync_targets();
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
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
        if(scene->prediction)scene->prediction->restore(std::move(*state));
        else scene->prediction=std::make_unique<NativeActorPrediction>(rules,std::move(*state),scene->collision,scene->actors,scene->resources,scene->cooldowns);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_input(nautilus_motion_scene* scene,Vec3 movement,Vec3 facing,
    uint32_t flags,uint32_t command,uint64_t target,uint64_t item,uint32_t update_continuous){
    if(!scene||!scene->prediction||flags>63||!valid_input_direction(movement)||!valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;auto& actor=p.actor();
        if(item)return p.actions.queue_switch(actor,item);
        if(command==actor_cancel_ability_command)
            return ActorInputController::submit_motion(actor,{}, {},0,actor_cancel_ability_command,0,bool(update_continuous));
        if(command>=actor_move_command)return NAUTILUS_INVALID_ARGUMENT;
        // 目标准入由共享动作系统判定。待确认命令仍保存在网络输入历史，不能伪造本地动作。
        if(const auto request=decode_ability_request({command,target,{},actor.id})){
            const auto admission=p.actions.target_admission(*request);
            if(!admission){
                if(update_continuous){
                    const auto rc=ActorInputController::submit_motion(actor,movement,facing,flags,0,0,true);
                    if(rc!=NAUTILUS_OK)return rc;
                }
                return admission.code();
            }
        }
        return ActorInputController::submit_motion(actor,movement,facing,flags,command,target,bool(update_continuous));
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_aim(nautilus_motion_scene* scene,Vec3 camera,Vec3 direction){
    if(!scene||!scene->prediction||!finite(camera)||!valid_unit(direction))return NAUTILUS_INVALID_ARGUMENT;
    auto& p=*scene->prediction;
    return set_actor_aim(p.actor(),camera,direction,p.foot_radius(p.actor()))?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;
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
nautilus_error nautilus_motion_scene_actor_step(nautilus_motion_scene* scene,
    nautilus_motion_state* motion,nautilus_actor_combat_frame* frame){
    if(!scene||!scene->prediction||!motion||!frame)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;auto& a=p.actor();
        const ActorSimulationPorts ports{
            {scene,
                [](void* u,const ActorRuntime& actor){
                    const auto& s=*static_cast<nautilus_motion_scene*>(u);
                    return ActorMotionFacts{s.prediction->facts.movement_speed_mps,s.collision.surface(actor.pose.p)};
                },
                [](void* u,Pose direction,double speed){
                    const auto& s=*static_cast<nautilus_motion_scene*>(u);
                    return motion_ground_speed(direction,speed,s.radius,s.gravity,[&](Vec3 up){return s.collision.height(up);});
                },
                [](void* u,ActorRuntime& actor,const MotionStep& motion,double dt){
                    auto& s=*static_cast<nautilus_motion_scene*>(u);
                    const auto& rules=s.prediction->rules;
                    const auto body=rules.geometry.body(actor.kind);
                    s.collision.step(actor,actor.control->air_jump_ready_,rules.config.player_radius_m,body.height,
                        motion.delta,dt,true,s.gravity,s.actors);
                    return true;
                }
            },
            p.world_query(),p.effect_port()
        };
        if(p.facts.alive)scene->simulation.step(std::span<ActorRuntime>(&a,1),p.actions,ports);
        return nautilus_motion_scene_actor_frame(scene,motion,frame);
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
}
