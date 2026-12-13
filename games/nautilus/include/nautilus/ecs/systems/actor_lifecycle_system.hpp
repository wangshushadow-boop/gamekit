#pragma once
#include "nautilus/surface/combat_executor.hpp"
#include "nautilus/ecs/systems/world_system.hpp"
#include <optional>
namespace nautilus {
class CharacterDomain;
// 实例生命周期统一处理角色模板、生成、重生和关联状态回收，不依赖 Game。
class ActorLifecycleSystem {
public:
    ActorLifecycleSystem(const Config& config,const Planet& planet,ActorWorld& actors,
        gamekit::character::CharacterManager& characters,InventorySystem& inventory,
        SurfaceCombatExecutor& combat,SpatialSystem& spatial,const WorldSystem& world,CharacterDomain* domain=nullptr)
        :config_(config),planet_(planet),actors_(actors),characters_(characters),inventory_system_(inventory),
         combat_executor_(combat),spatial_system_(spatial),world_(world),domain_(domain){}
    void capture(PlanetProgress& out)const;
    void spawn_actors(const std::string& yaml);
    EntityId spawn_at(const ActorProfile& profile,Pose pose,GroupRules rules,
        std::shared_ptr<const business::civilization::npc::Order> order={});
    void respawn(ActorId id);
private:
    void append_actor(ActorRuntime actor);
    std::optional<Pose> random_combatant_pose(uint32_t salt,bool nearby) const;
    bool safe_spawn(Vec3 p) const;
    double distance(Vec3 a,Vec3 b)const{return spatial_system_.distance(a,b);}
    double resource_radius(uint32_t kind)const noexcept{return spatial_system_.resource_radius(kind);}
    const Config& config_;
    const Planet& planet_;
    ActorWorld& actors_;
    gamekit::character::CharacterManager& characters_;
    InventorySystem& inventory_system_;
    SurfaceCombatExecutor& combat_executor_;
    SpatialSystem& spatial_system_;
    const WorldSystem& world_;
    CharacterDomain* domain_;
};
}
