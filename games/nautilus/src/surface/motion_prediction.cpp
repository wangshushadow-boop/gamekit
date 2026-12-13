#include "nautilus/surface/actor_snapshot.hpp"
#include "nautilus/business/simulation/motion.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/surface/planet_collision_scene.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <memory>
#include <limits>
#include "nautilus/spatial/scene_grid.hpp"
#include "nautilus/core/system_scheduler.hpp"
#include "nautilus/rules/config_document.hpp"
#include <unordered_set>

using namespace nautilus;
namespace {
// 使用现有 YAML 加载器构造独立不可变规则包；不会运行本地 Game 或复制玩法规则。
struct SurfaceRuleBundle {
    Config config;
    AbilitySystem abilities;
    WeaponSystem weapons;
    CombatGeometry geometry;
    ActionPolicies policies;
    StatusRules status;
    GroupRules groups;
    PerformanceConfig performance;
    uint64_t revision=0;
    SurfaceRuleBundle(const std::filesystem::path& root,double radius,uint64_t version)
        :config(load_game_config(root)),geometry(CombatGeometry::load(root)),
         policies(load_action_policies(root)),
         status(load_status_rules(root)),
         groups(GroupRules{}),
         performance(load_performance_config(root)),revision(version){
        config.radius=radius; // 星球创建期半径来自权威地图，不取客户端默认星球。
        abilities.load(root);weapons.load(root,abilities,GearCatalog::load(root));
    }
    SurfacePredictionRules view()const noexcept{return {config,weapons,abilities,geometry,policies,status,groups};}
};
// 局部角色只持有自身已知事实。无真实 CharacterManager、InventorySystem 或世界效果对象。
class SurfaceActorPrediction {
public:
    SurfacePredictionRules rules;
    ActorPrediction core;
    PlanetCollisionScene& collision;
    const std::vector<nautilus_motion_collider>& rows;
    const std::vector<nautilus_motion_obstacle>& resources;
    const std::vector<uint8_t>& cooldowns;
    SceneIndex cells;

    SurfaceActorPrediction(SurfacePredictionRules r,ActorPredictionState snapshot,PlanetCollisionScene& world,
        const std::vector<nautilus_motion_collider>& visible_rows,const std::vector<nautilus_motion_obstacle>& resource_rows,
        const std::vector<uint8_t>& ready,const PerformanceConfig& performance)
        :rules(r),core(r.config,r.weapons,r.abilities,r.policies,r.status,surface_spatial_rules(r.config.radius),std::move(snapshot)),
         collision(world),rows(visible_rows),resources(resource_rows),cooldowns(ready),
         cells(SphericalSpace{r.config.radius},performance.cell_m,performance.spatial_index){
        for(size_t i=0;i<resources.size();++i)cells.put(resources[i].id,resources[i].p,Layer::resource,i);
        sync_targets();
        core.set_world_query(world_query());
    }
    void restore(ActorPredictionState snapshot){
        core.restore(std::move(snapshot));sync_targets();
    }
    // 将球面公开碰撞事实转换为共享预测内核的目标值状态。
    void sync_targets(){
        const auto self=actor().id;
        std::vector<PredictedTargetFact> visible;visible.reserve(rows.size());
        cells.clear(Layer::actor);
        for(size_t i=0;i<rows.size();++i){
            const auto& row=rows[i];if(!row.id||row.id==self)continue;
            MotionBodyState body;
            body.pose={row.up,toward(row.up,{0,0,-1})};
            surface_height(body)=std::max(0.,std::sqrt(dot(row.base,row.base))-rules.config.radius-collision.height(row.up));sync_surface_motion(body);
            visible.push_back({row.id,row.kind,row.mode,body,row.attackable!=0});
            cells.put(row.id,row.up,Layer::actor,i);
        }
        core.sync_targets(visible);
    }
    const nautilus_motion_collider* row(ActorId id)const noexcept{
        const auto i=cells.payload(id,Layer::actor);return i?&rows[*i]:nullptr;
    }
    SpatialFrame frame(const ActorRuntime& a)const noexcept{
        return surface_actor_frame(a,rules.config.radius,collision.height(a.pose.p));
    }
    std::optional<MotionTarget> target(const ActorRuntime& a,ActorId id)const{
        const auto* t=row(id);if(!t)return {};
        return MotionTarget{id,t->up,{t->base,t->up},
            core.actions().can_attack(a.id,id),collision.visible(a.pose.p,t->up),t->kind};
    }
    double ray_distance(const ActorRuntime& a,Vec3 origin,Vec3 direction,double length)const{
        WorldRayTrace ray(origin,direction,length);
        for(const auto& row:rows){
            if(!core.actions().can_attack(a.id,row.id))continue;
            ray.actor(row.id,body_capsule(row.base,row.up,0.,rules.geometry.body(row.kind)));
        }
        collision.trace_static(ray,origin,direction);
        return ray.contact().distance;
    }
    ActorWorldQuery world_query()const noexcept{
        return {this,&rules.geometry,
            [](const void* u,const ActorRuntime& a){return static_cast<const SurfaceActorPrediction*>(u)->frame(a);},
            [](const void* u,const ActorRuntime& a,ActorId id){return static_cast<const SurfaceActorPrediction*>(u)->target(a,id);},
            [](const void* u,Vec3 up,double range){
                return static_cast<const SurfaceActorPrediction*>(u)->cells.ids_within(up,range,layer(Layer::actor));
            },
            [](const void* u,EntityId id)->std::optional<MotionResource>{
                const auto& p=*static_cast<const SurfaceActorPrediction*>(u);
                const auto slot=p.cells.payload(id,Layer::resource);
                if(!slot)return {};
                const auto i=*slot;
                const auto& row=p.resources[i];
                return MotionResource{row.p,surface_frame(row.p,p.rules.config.radius+p.collision.height(row.p)),row.radius,row.kind,p.cooldowns[i]==0};
            },
            [](const void* u,Vec3 up,double range){
                return static_cast<const SurfaceActorPrediction*>(u)->cells.ids_within(up,range,layer(Layer::resource));
            },
            [](const void* u,const ActorRuntime& a,Vec3 origin,Vec3 direction,double length){
                return static_cast<const SurfaceActorPrediction*>(u)->ray_distance(a,origin,direction,length);
            },
            true,
            [](const void* u,const ActorRuntime& a,bool directional){
                const auto& p=*static_cast<const SurfaceActorPrediction*>(u);
                return !directional||surface_height(a)<=p.rules.config.charge_height;
            }
        };
    }
    ActorRuntime& actor()noexcept{return core.actor();}
    const ActorRuntime& actor()const noexcept{return core.actor();}
};
}
struct nautilus_motion_scene {
    double radius,gravity;
    PlanetCollisionScene collision;
    std::vector<nautilus_motion_collider> actors;
    std::vector<nautilus_motion_obstacle> resources;
    std::vector<uint8_t> cooldowns;
    std::unique_ptr<SurfaceRuleBundle> rules;
    std::unique_ptr<SurfaceActorPrediction> prediction;
    nautilus_motion_scene(double r,double g,std::span<const nautilus_terrain_sample> samples,uint32_t capacity)
        :radius(r),gravity(g),collision(r,samples,capacity){}
};
namespace {
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool positive(double x){return std::isfinite(x)&&x>0;}
bool obstacle(const nautilus_motion_obstacle& v){return valid_unit(v.p)&&positive(v.radius);}
bool collider(const nautilus_motion_collider& v){return finite(v.base)&&std::isfinite(dot(v.base,v.base))&&valid_unit(v.up)&&
    positive(v.radius)&&positive(v.height)&&v.kind<=NAUTILUS_APPEARANCE_BEAST&&v.mode<=NAUTILUS_RETURN&&v.attackable<=1;}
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
        std::unordered_set<EntityId> ids;
        for(uint32_t i=0;i<nr;++i)
            if(!resources[i].id||resources[i].id>max_entity_id||!ids.insert(resources[i].id).second)return NAUTILUS_INVALID_ARGUMENT;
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
        std::unordered_set<EntityId> ids;
        for(const auto& resource:s->resources)ids.insert(resource.id);
        const auto unique=[&](EntityId id){return id&&id<=max_entity_id&&ids.insert(id).second;};
        for(uint32_t i=0;i<nb;++i)if(!unique(buildings[i].id))return NAUTILUS_INVALID_ARGUMENT;
        for(uint32_t i=0;i<count;++i)if(!unique(rows[i].id))return NAUTILUS_INVALID_ARGUMENT;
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
        const auto path=std::filesystem::path(reinterpret_cast<const char8_t*>(root));
        const auto documents=load_documents(path);
        ConfigScope scope(path,documents);
        auto next=std::make_unique<SurfaceRuleBundle>(path,scene->radius,revision);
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
        auto state=decode_surface_actor_snapshot(snapshot,rules);
        if(!state)return NAUTILUS_CONFIG_ERROR;
        if(scene->prediction)scene->prediction->restore(std::move(*state));
        else scene->prediction=std::make_unique<SurfaceActorPrediction>(rules,std::move(*state),scene->collision,scene->actors,scene->resources,scene->cooldowns,scene->rules->performance);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_input(nautilus_motion_scene* scene,Vec3 movement,Vec3 facing,
    uint32_t flags,uint32_t command,uint64_t target,uint64_t item,uint32_t update_continuous){
    if(!scene||!scene->prediction||flags>63||!valid_input_direction(movement)||!valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;auto& actor=p.actor();
        if(!p.core.facts().alive||actor.behavior.mode==NAUTILUS_REST)return NAUTILUS_DENIED;
        if(item)return p.core.actions().queue_switch(actor,item);
        if(command==actor_cancel_ability_command)
            return ActorInputController::submit_motion(actor,{}, {},0,actor_cancel_ability_command,0,bool(update_continuous));
        if(command>=actor_internal_command_base)return NAUTILUS_INVALID_ARGUMENT;
        // 完整请求进入共同固定步；目标未知、动作拒绝和缓存由同一准入规则反馈。
        return ActorInputController::submit_motion(actor,movement,facing,flags,command,target,bool(update_continuous));
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_aim(nautilus_motion_scene* scene,Vec3 camera,Vec3 direction){
    if(!scene||!scene->prediction||!finite(camera)||!valid_unit(direction))return NAUTILUS_INVALID_ARGUMENT;
    auto& p=*scene->prediction;
    return set_actor_aim(p.actor(),camera,direction,p.frame(p.actor()))?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error nautilus_motion_scene_actor_results(nautilus_motion_scene* scene,nautilus_action_result* out,uint32_t capacity,uint32_t* written){
    if(!scene||!scene->prediction||!written||(!out&&capacity))return NAUTILUS_INVALID_ARGUMENT;
    const auto& results=scene->prediction->actor().control->results_;
    *written=static_cast<uint32_t>(results.size());
    if(!out)return NAUTILUS_OK;
    if(capacity<results.size())return NAUTILUS_BUFFER_TOO_SMALL;
    std::copy(results.begin(),results.end(),out);return NAUTILUS_OK;
}
nautilus_error nautilus_motion_scene_actor_frame(nautilus_motion_scene* scene,nautilus_motion_state* motion,nautilus_actor_combat_frame* frame){
    if(!scene||!scene->prediction||!motion||!frame)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;const auto& actor=p.actor();
        *motion=capture_surface_motion(actor);
        const auto foot=p.frame(actor).origin;
        *frame=sample_surface_actor_combat(actor,p.core.actions(),p.rules.weapons,p.rules.geometry,foot);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actor_step(nautilus_motion_scene* scene,
    nautilus_motion_state* motion,nautilus_actor_combat_frame* frame){
    if(!scene||!scene->prediction||!motion||!frame)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto& p=*scene->prediction;
        const ActorMotionPort motion_port{scene,
                [](void* u,const ActorRuntime& actor){
                    const auto& s=*static_cast<nautilus_motion_scene*>(u);
                    return ActorMotionFacts{s.prediction->core.facts().movement_speed_mps,motion_surface_scale(s.collision.surface(actor.pose.p))};
                },
                [](void* u,Pose direction,double speed){
                    const auto& s=*static_cast<nautilus_motion_scene*>(u);
                    return motion_ground_speed(direction,speed,s.radius,s.gravity,[&](Vec3 up){return s.collision.height(up);});
                },
                [](void* u,ActorRuntime& actor,const MotionStep& motion,double dt){
                    using namespace business::simulation::motion;
                    const CollisionFacts facts{u,[](void* user,ActorRuntime& a,const MotionStep& step,double seconds){
                        auto& s=*static_cast<nautilus_motion_scene*>(user);
                        const auto& rules=s.prediction->rules;
                        const auto body=rules.geometry.body(a.profile.appearance);
                        return s.collision.step(a,a.jump_motion.air_jump_ready_,rules.config.player_radius_m,body.height,
                            step.delta,seconds,true,s.gravity,s.actors);
                    }};
                    return submit_motion(actor,motion,dt,facts);
                }
        };
        p.core.step(motion_port,p.world_query());
        return nautilus_motion_scene_actor_frame(scene,motion,frame);
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
}
