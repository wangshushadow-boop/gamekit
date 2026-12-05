#pragma once
#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/systems/world_system.hpp"
namespace nautilus {
// 实例生命周期统一处理角色模板、生成、重生和关联状态回收，不依赖 Game。
class ActorLifecycleSystem {
public:
    ActorLifecycleSystem(const Config& config,const Planet& planet,ActorRegistry& actors,
        gamekit::character::CharacterManager& characters,InventorySystem& inventory,PlayerAssetsSystem& assets,
        ActionSystem& actions,CombatExecutor& combat,SpatialSystem& spatial,const WorldSystem& world)
        :config_(config),planet_(planet),actors_(actors),characters_(characters),inventory_system_(inventory),
         assets_(assets),action_system_(actions),combat_executor_(combat),spatial_system_(spatial),world_(world){}
    void register_templates(const std::filesystem::path& root);
    void initialize_actors();
    void spawn_wildlife();
    void spawn_combatants(const std::filesystem::path& root,const std::string& yaml={});
    void respawn(size_t index);
private:
    bool random_combatant_pose(Pose& pose,uint32_t salt,bool nearby) const;
    bool safe_spawn(Vec3 p) const;
    uint64_t create_actor(uint32_t kind,std::string_view faction={});
    ActorRuntime& player_actor()noexcept{return actors_.player();}
    PlayerState& player_state()noexcept{return *player_actor().control;}
    AbilityRuntime& combat_state()noexcept{return *player_actor().combat;}
    double distance(Vec3 a,Vec3 b)const{return spatial_system_.distance(a,b);}
    double resource_radius(uint32_t kind)const noexcept{return spatial_system_.resource_radius(kind);}
    const Config& config_;
    const Planet& planet_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    InventorySystem& inventory_system_;
    PlayerAssetsSystem& assets_;
    ActionSystem& action_system_;
    CombatExecutor& combat_executor_;
    SpatialSystem& spatial_system_;
    const WorldSystem& world_;
};
}
