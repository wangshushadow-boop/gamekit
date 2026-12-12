#pragma once
#include "nautilus/ecs/components/actor_runtime.hpp"
#include "nautilus/ecs/systems/motion_ports.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include <cmath>
#include <optional>
#include <vector>
#include <utility>
namespace nautilus {
struct Config;
class WeaponSystem;
// 预测与权威唯一的只读世界事实契约。空 optional 表示未知，不代表已死亡或不敌对。
struct MotionResource {
    Vec3 position{};
    SpatialFrame frame;
    double radius=0;
    uint32_t kind=0;
    bool ready=false;
};
struct ActorWorldQuery {
    const void* user=nullptr;
    const CombatGeometry* geometry=nullptr;
    SpatialFrame (*frame)(const void*,const ActorRuntime&)=nullptr;
    std::optional<MotionTarget> (*target)(const void*,const ActorRuntime&,ActorId)=nullptr;
    std::vector<ActorId> (*nearby)(const void*,Vec3,double)=nullptr;
    std::optional<MotionResource> (*resource)(const void*,EntityId)=nullptr;
    std::vector<EntityId> (*resources_near)(const void*,Vec3,double)=nullptr;
    double (*ray_distance)(const void*,const ActorRuntime&,Vec3,Vec3,double)=nullptr;
    bool partial_world=false;
    // 只有提供资源交互能力的场景才附加自身可达性约束。
    bool (*gather_reachable)(const void*,const ActorRuntime&,bool directional)=nullptr;
};
struct ActorEffectPort {
    void* user=nullptr;
    void (*commit)(void*,ActorRuntime&,const AbilityTick&)=nullptr;
    bool (*contact)(void*,ActorRuntime&,ActorId)=nullptr; // 自身能力的接触提交，仅权威场景实现
};
struct ActorAimFacts {Vec3 origin{};std::optional<Vec3> point;};
inline Vec3 action_direction(Vec3 origin,std::optional<Vec3> target)noexcept{
    if(!target)return {};
    const auto d=sub(*target,origin);
    const double length=std::sqrt(dot(d,d));
    return length>1e-8?scale(d,1/length):Vec3{};
}
struct WorldRayContact {double distance=0;ActorId actor=0;bool hit=false,shield=false;};
// 数据源仅枚举已知形状；最近接触、胶囊/盾面/障碍求交和同距仲裁只有这一份规则。
class WorldRayTrace {
public:
    WorldRayTrace(Vec3 origin,Vec3 direction,double length):origin_(origin),direction_(direction),length_(length),nearest_{length}{}
    void actor(ActorId id,Capsule body,const std::optional<std::pair<SocketFrame,ShieldProfile>>& shield={})noexcept;
    void obstacle(Vec3 base,Vec3 up,double radius,double height)noexcept;
    void terrain(std::optional<double> hit)noexcept;
    const WorldRayContact& contact()const noexcept{return nearest_;}
private:
    Vec3 origin_,direction_;
    double length_;
    WorldRayContact nearest_;
};
bool gatherable(const ActorRuntime&,Vec3 position,bool ready,const Config&,bool directional,const ActorSpatialRules&)noexcept;
std::optional<EntityId> nearest_gather_resource(const ActorRuntime&,const Config&,const ActorWorldQuery&,
    std::optional<uint32_t> kind,bool directional,const ActorSpatialRules&);
std::optional<ActorAimFacts> resolve_actor_aim(const ActorRuntime&,const AbilityExecution&,const WeaponSystem&,const ActorWorldQuery&);
bool set_actor_aim(ActorRuntime&,Vec3 camera,Vec3 direction,SpatialFrame frame)noexcept;
std::optional<double> ray_cylinder_distance(Vec3 origin,Vec3 direction,double length,Vec3 base,Vec3 up,double radius,double height)noexcept;
}
