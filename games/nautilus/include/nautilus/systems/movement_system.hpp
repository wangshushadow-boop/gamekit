#pragma once
#include <limits>
#include "nautilus/systems/combat_geometry.hpp"
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/planet.hpp"
#include "gamekit/character/character_manager.hpp"
namespace nautilus {
class ActionSystem;
// 移动依赖动作域公开的状态查询和体力接口，不持有 Game。
class MovementSystem {
public:
    MovementSystem(const Config& config,SpatialSystem& spatial,ActorRegistry& actors,
        gamekit::character::CharacterManager& characters,const Planet& planet)
        :config_(config),spatial_(spatial),actors_(actors),characters_(characters),planet_(planet){set_bodies(CombatGeometry{});}
    bool execute(ActorRuntime& actor,const ActorCommand& command,double distance_m,double dt,
        bool avoid,bool slide=false,double limit_m=std::numeric_limits<double>::infinity()) noexcept;
    double update_player(double dt,ActionSystem& actions,bool projectile){return update_actor(actors_.player(),dt,actions,projectile);}
    double update_actor(ActorRuntime& player,double dt,ActionSystem& actions,bool projectile);
    bool water_at(Vec3 p)const;
    // 地面步速换算为球面移动速度，负值表示倒退。
    double ground_speed(Pose direction,double speed_mps)const noexcept;
    void set_bodies(const CombatGeometry& geometry){
        for(unsigned i=0;i<bodies_.size();++i)bodies_[i]=geometry.body(i);
    }
private:
    double body_radius(unsigned kind) const noexcept {
        return kind==NAUTILUS_PLAYER?config_.player_radius_m:bodies_[kind].radius;
    }
    double max_body_radius() const noexcept;
    std::array<BodyProfile,3> bodies_;
    const Config& config_;
    SpatialSystem& spatial_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    const Planet& planet_;
};
}
