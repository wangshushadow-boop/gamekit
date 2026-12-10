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
    std::unordered_map<ActorId,size_t> targets;
    ActionSystem actions;

    NativeActorPrediction(ActorSimulationRules r,ActorSimulationState snapshot,PlanetCollisionScene& world,
        const std::vector<nautilus_motion_collider>& visible_rows,const std::vector<nautilus_motion_obstacle>& resource_rows)
        :rules(r),collision(world),rows(visible_rows),resources(resource_rows),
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
        return rules.config.radius+collision.height(a.pose.p)+a.height_+a.support_offset_m;
    }
    std::optional<MotionTarget> target(const ActorRuntime& a,ActorId id)const{
        const auto* t=row(id);if(!t)return {};
        return MotionTarget{id,t->up,std::sqrt(dot(t->base,t->base)),
            t->attackable!=0&&t->mode!=NAUTILUS_REST,collision.visible(a.pose.p,t->up)};
    }
    void on_effect(const AbilityEffect& effect){
        if(effect.source!=actor().id)return;
        if(effect.kind==AbilityEffectKind::select_target){
            if(effect.target==UINT64_MAX)return;
            auto& a=actor();
            // 采集可用性属于世界权威；只有明确攻击目标或普通武器才在本地选择角色。
            if(!effect.target&&rules.weapons.gathers(a.combat->attack_gear_,rules.abilities))return;
            std::vector<MotionTarget> candidates;
            const double range=std::max(actions.attack_range(a),rules.config.melee_assist_range_m);
            for(const auto& t:rows){
                if(!t.id||!t.attackable||t.id==a.id||(effect.target&&effect.target!=t.id)||
                    angular(a.pose.p,t.up)*rules.config.radius>range)continue;
                if(const auto fact=target(a,t.id))candidates.push_back(*fact);
            }
            select_motion_target(a,effect.target,rules.config,actions,rules.weapons,foot_radius(a),candidates);
        }else if(effect.kind==AbilityEffectKind::launch_projectile){
            // 只提交影子动作状态，绝不生成真实箭、伤害或物品。
            actor().combat->attack_resolved_=true;actor().combat->aim_ray_.reset();
        }
    }
    std::optional<ActorAimFacts> aim(const ActorRuntime& a,const AbilityExecution& active)const{
        const auto& profile=rules.weapons.profile(active.gear);
        const double h=profile.attack&&profile.attack->projectile?profile.attack->projectile->launch_height_m:rules.geometry.body(a.kind).height*.5;
        const auto origin=scale(a.pose.p,foot_radius(a)+h);
        std::optional<Vec3> point;
        if(active.kind==AbilityKind::gather&&a.combat->gather_target_){
            const auto i=*a.combat->gather_target_;
            if(i>=resources.size())return {};
            const auto& resource=resources[i];
            const double height=resource.kind==NAUTILUS_WOOD?rules.geometry.body(a.kind).height*.5:resource.radius;
            point=scale(resource.p,rules.config.radius+collision.height(resource.p)+height);
        }else if(active.target&&active.target!=UINT64_MAX){
            const auto* t=row(active.target);
            if(!t)return {}; // 未知信息保留最后权威指向
            if(t->attackable)point=add(t->base,scale(t->up,rules.geometry.body(t->kind).height*.5));
        }else if((active.kind==AbilityKind::aim||active.kind==AbilityKind::projectile)&&a.combat->aim_ray_){
            const auto& ray=*a.combat->aim_ray_;
            // 镜头射线的最终盾牌/命中点由权威射线查询决定；本地仅预测已知视线方向。
            const double range=rules.weapons.range(active.gear)+std::sqrt(dot(sub(ray.camera,origin),sub(ray.camera,origin)));
            point=add(ray.camera,scale(ray.direction,range));
            if(dot(sub(*point,origin),ray.direction)<=0)point=add(origin,scale(ray.direction,range));
        }
        return ActorAimFacts{origin,point};
    }
    ActorAbilityPort world_port()noexcept{
        return {this,
            [](void* u,const ActorRuntime& a){return static_cast<NativeActorPrediction*>(u)->foot_radius(a);},
            [](void* u,const ActorRuntime& a,ActorId id){return static_cast<NativeActorPrediction*>(u)->target(a,id);},
            [](void* u,const ActorRuntime& a,const AbilityExecution& active){return static_cast<NativeActorPrediction*>(u)->aim(a,active);},
            [](void*,ActorRuntime& a,const AbilityTick& tick){
                if(tick.active_window&&tick.execution.kind==AbilityKind::projectile){
                    a.combat->attack_resolved_=true;a.combat->aim_ray_.reset();
                }
            },
            true
        };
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
            [this](Vec3 a,Vec3 b){return collision.visible(a,b);},
            [this](ActorId source,ActorId target){
                const auto* t=row(target);return source==actor().id&&facts.alive&&t&&t->attackable&&t->mode!=NAUTILUS_REST;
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
        for(uint32_t i=0;i<nr;++i)s->collision.add_resource(resources[i]);
        s->collision.optimize();
        *out=s.release();return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
void nautilus_motion_scene_destroy(nautilus_motion_scene* s){delete s;}
nautilus_error nautilus_motion_scene_buildings(nautilus_motion_scene* s,const nautilus_motion_obstacle* rows,uint32_t count){
    if(!s||count>128||!valid_rows(rows,count,obstacle))return NAUTILUS_INVALID_ARGUMENT;
    try{s->collision.buildings({rows,count});return NAUTILUS_OK;}catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actors(nautilus_motion_scene* s,const nautilus_motion_collider* rows,uint32_t count){
    if(!s||count>2048||!valid_rows(rows,count,collider))return NAUTILUS_INVALID_ARGUMENT;
    try{
        std::unordered_set<ActorId> ids;
        for(uint32_t i=0;i<count;++i)if(rows[i].id&&!ids.insert(rows[i].id).second)return NAUTILUS_INVALID_ARGUMENT;
        if(count)s->actors.assign(rows,rows+count);else s->actors.clear();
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
        else scene->prediction=std::make_unique<NativeActorPrediction>(rules,std::move(*state),scene->collision,scene->actors,scene->resources);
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
        if(target&&target!=UINT64_MAX&&target!=actor.id&&!p.row(target)&&decode_ability_request({command,target,{},actor.id})){
            if(!update_continuous)return NAUTILUS_OK;
            command=0;target=0;
        }
        return ActorInputController::submit_motion(actor,movement,facing,flags,command,target,bool(update_continuous));
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_aim(nautilus_motion_scene* scene,Vec3 camera,Vec3 direction){
    if(!scene||!scene->prediction||!finite(camera)||!valid_unit(direction))return NAUTILUS_INVALID_ARGUMENT;
    auto& p=*scene->prediction;
    const auto offset=sub(camera,scale(p.actor().pose.p,p.foot_radius(p.actor())));
    if(dot(offset,offset)>70.*70.)return NAUTILUS_INVALID_ARGUMENT;
    p.actor().combat->aim_ray_=AimRay{camera,direction};return NAUTILUS_OK;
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
        struct StepWorld {nautilus_motion_scene& scene;double radius,height;};
        StepWorld world{*scene,radius,height};
        const ActorSimulationPorts ports{
            {&world,
                [](void* u,const ActorRuntime& actor){
                    const auto& w=*static_cast<StepWorld*>(u);
                    return ActorMotionFacts{w.scene.prediction->facts.movement_speed_mps,w.scene.collision.surface(actor.pose.p)};
                },
                [](void* u,Pose direction,double speed){
                    const auto& s=static_cast<StepWorld*>(u)->scene;
                    return motion_ground_speed(direction,speed,s.radius,s.gravity,[&](Vec3 up){return s.collision.height(up);});
                },
                [](void* u,ActorRuntime& actor,const MotionStep& motion,double dt){
                    auto& w=*static_cast<StepWorld*>(u);
                    w.scene.collision.step(actor,actor.control->air_jump_ready_,w.radius,w.height,motion.delta,dt,true,w.scene.gravity,w.scene.actors);
                    return true;
                }
            },
            p.world_port()
        };
        if(p.facts.alive)scene->simulation.step(std::span<ActorRuntime>(&a,1),p.actions,ports);
        return nautilus_motion_scene_actor_frame(scene,motion,frame);
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
}
