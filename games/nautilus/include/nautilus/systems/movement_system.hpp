#pragma once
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
        :config_(config),spatial_(spatial),actors_(actors),characters_(characters),planet_(planet){}
    bool execute(ActorRuntime& actor,const ActorCommand& command,double distance_m,bool avoid,bool slide=false) noexcept;
    double update_player(double dt,ActionSystem& actions,bool projectile){return update_actor(actors_.player(),dt,actions,projectile);}
    double update_actor(ActorRuntime& player,double dt,ActionSystem& actions,bool projectile);
private:
    bool water_at(Vec3 p)const;
    const Config& config_;
    SpatialSystem& spatial_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    const Planet& planet_;
};
}
