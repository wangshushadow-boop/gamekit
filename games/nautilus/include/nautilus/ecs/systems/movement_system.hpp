#pragma once
#include <limits>
#include <functional>
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "nautilus/ecs/systems/spatial_system.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/surface/motion_rules.hpp"
#include "gamekit/character/character_manager.hpp"
namespace nautilus {
enum class MotionResult;
struct ActorMotionFacts;
struct ActorMotionPort;
// 权威世界的空间与物理端口；角色姿态、动作时钟和意图推进由 ActorSimulation 管理。
class MovementSystem {
public:
    MovementSystem(const Config& config,SpatialSystem& spatial,ActorWorld& actors,
        gamekit::character::CharacterManager& characters,const Planet& planet)
        :config_(config),spatial_(spatial),actors_(actors),characters_(characters),planet_(planet){set_bodies(CombatGeometry{});}
    ActorMotionPort simulation_port() noexcept;
    using Collider=nautilus_motion_collider;
    BodyProfile body_profile(unsigned kind) const noexcept {
        return surface_body_profile(config_,kind,bodies_[kind]);
    }
    using PlayerMotion=std::function<bool(ActorRuntime&,BodyProfile,Vec3,double,std::span<const Collider>)>;
    void set_player_motion(PlayerMotion motion){player_motion_=std::move(motion);}
    std::optional<Pose> player_spawn(std::span<const Pose> reserved={})const;
    bool can_occupy(Vec3 p,double radius,ActorId ignore=0)const;
    bool water_at(Vec3 p)const;
    // 地面步速换算为球面移动速度，负值表示倒退。
    double ground_speed(Pose direction,double speed_mps)const noexcept;
    void set_bodies(const CombatGeometry& geometry){
        for(unsigned i=0;i<bodies_.size();++i)bodies_[i]=geometry.body(i);
    }
private:
    ActorMotionFacts motion_facts(const ActorRuntime& actor)const;
    bool move_reference(ActorRuntime& actor,const MotionStep& motion,double dt);
    MotionResult submit_motion(ActorRuntime& actor,const MotionStep& motion,double dt);
    void reference_vertical(ActorRuntime& actor,double dt);
    double body_radius(unsigned kind) const noexcept {
        return body_profile(kind).radius;
    }
    // 物理后端按角色能力选择，不按网络身份；轻量动物仍使用参考移动器。
    bool uses_jolt(const ActorRuntime& actor)const noexcept{
        return bool(player_motion_)&&actor.present()&&actor.profile.appearance==NAUTILUS_APPEARANCE_HUMAN;
    }
    bool move_player(ActorRuntime& actor,Vec3 delta,double dt);
    PlayerMotion player_motion_;
    double max_body_radius() const noexcept;
    std::array<BodyProfile,3> bodies_;
    const Config& config_;
    SpatialSystem& spatial_;
    ActorWorld& actors_;
    gamekit::character::CharacterManager& characters_;
    const Planet& planet_;
};
}
