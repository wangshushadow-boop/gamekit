#pragma once
#include "nautilus/actor/actor_runtime.hpp"
#include "nautilus/systems/combat_geometry.hpp"
#include <vector>
#include <utility>
namespace nautilus {
struct Config;
class WeaponSystem;
// 预测与权威唯一的只读世界事实契约。空 optional 表示未知，不代表已死亡或不敌对。
struct MotionResource {
    Vec3 up{};
    double ground_radius=0,radius=0;
    uint32_t kind=0;
    bool ready=false;
};
struct ActorWorldQuery {
    const void* user=nullptr;
    const CombatGeometry* geometry=nullptr;
    double (*foot_radius)(const void*,const ActorRuntime&)=nullptr;
    std::optional<MotionTarget> (*target)(const void*,const ActorRuntime&,ActorId)=nullptr;
    std::vector<ActorId> (*nearby)(const void*,Vec3,double)=nullptr;
    std::optional<MotionResource> (*resource)(const void*,size_t)=nullptr;
    std::vector<size_t> (*resources_near)(const void*,Vec3,double)=nullptr;
    double (*ray_distance)(const void*,const ActorRuntime&,Vec3,Vec3,double)=nullptr;
    bool partial_world=false;
};
struct ActorEffectPort {
    void* user=nullptr;
    void (*commit)(void*,ActorRuntime&,const AbilityTick&)=nullptr;
};
struct ActorAimFacts {Vec3 origin{};std::optional<Vec3> point;};
// 角色足底半径是运动、目标事实、碰撞代理与受击几何的同一坐标契约。
inline double actor_foot_radius(const MotionBodyState& a,double planet_radius,double terrain_height)noexcept{
    return planet_radius+terrain_height+a.height_+a.support_offset_m;
}
inline Capsule actor_hit_capsule(Vec3 up,double foot_radius,BodyProfile body)noexcept{
    return body_capsule(scale(up,foot_radius),up,0.,body);
}
struct WorldRayContact {double distance=0;ActorId actor=0;bool hit=false,shield=false;};
// 数据源仅枚举已知形状；最近接触、胶囊/盾面/障碍求交和同距仲裁只有这一份规则。
class WorldRayTrace {
public:
    WorldRayTrace(Vec3 origin,Vec3 direction,double length):origin_(origin),direction_(direction),length_(length),nearest_{length}{}
    void actor(ActorId id,Capsule body,const std::optional<std::pair<SocketFrame,ShieldProfile>>& shield={})noexcept;
    void obstacle(Vec3 up,double ground_radius,double radius,double height)noexcept;
    void terrain(std::optional<double> hit)noexcept;
    const WorldRayContact& contact()const noexcept{return nearest_;}
private:
    Vec3 origin_,direction_;
    double length_;
    WorldRayContact nearest_;
};
bool gatherable(const ActorRuntime&,Vec3 up,bool ready,const Config&,bool directional)noexcept;
std::optional<size_t> nearest_gather_resource(const ActorRuntime&,const Config&,const ActorWorldQuery&,
    std::optional<uint32_t> kind,bool directional);
std::optional<ActorAimFacts> resolve_actor_aim(const ActorRuntime&,const AbilityExecution&,const WeaponSystem&,const ActorWorldQuery&);
bool set_actor_aim(ActorRuntime&,Vec3 camera,Vec3 direction,double foot_radius)noexcept;
// 提取且消费一次发射状态；两端共用，不生成任何实际投射物。
std::optional<ActorAimFacts> claim_projectile(ActorRuntime&,const AbilityExecution&,const WeaponSystem&,const ActorWorldQuery&);
std::optional<double> ray_cylinder_distance(Vec3 origin,Vec3 direction,double length,Vec3 base,Vec3 up,double radius,double height)noexcept;
template<class TerrainHeight>
std::optional<double> ray_terrain_distance(Vec3 origin,Vec3 direction,double length,double radius,TerrainHeight&& height){
    const auto below=[&](double t){
        const auto p=add(origin,scale(direction,t));const auto radial=std::sqrt(dot(p,p));
        return radial<1e-9||radial<=radius+height(scale(p,1/radial));
    };
    const double end=std::min(length,std::max(0.,-dot(origin,direction))+2*radius);
    for(double t=0;;t=std::min(t+.25,end)){
        if(below(t)){
            double lo=std::max(0.,t-.25),hi=t;
            for(int i=0;i<8;++i){const double mid=(lo+hi)*.5;if(below(mid))hi=mid;else lo=mid;}
            return hi;
        }
        if(t>=end)break;
    }
    return {};
}
}
