#pragma once
#include <limits>
#include <functional>
#include "nautilus/systems/combat_geometry.hpp"
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/planet.hpp"
#include "gamekit/character/character_manager.hpp"
namespace nautilus {
struct ActorMotionFacts;
struct ActorMotionPort;
struct MotionStep;
// 权威世界的空间与物理端口；角色姿态、动作时钟和意图推进由 ActorSimulation 管理。
class MovementSystem {
public:
    MovementSystem(const Config& config,SpatialSystem& spatial,ActorRegistry& actors,
        gamekit::character::CharacterManager& characters,const Planet& planet)
        :config_(config),spatial_(spatial),actors_(actors),characters_(characters),planet_(planet){set_bodies(CombatGeometry{});}
    // 轻量动物专用，拒绝所有带控制组件的角色，防止绕过固定步。
    bool move_animal(ActorRuntime& actor,const ActorCommand& command,double distance_m,double dt,
        bool avoid,bool slide=false,double limit_m=std::numeric_limits<double>::infinity());
    ActorMotionPort simulation_port() noexcept;
    using Collider=nautilus_motion_collider;
    BodyProfile body_profile(unsigned kind) const noexcept {
        return {body_radius(kind),bodies_[kind].height};
    }
    using PlayerMotion=std::function<void(ActorRuntime&,BodyProfile,Vec3,double,std::span<const Collider>)>;
    void set_player_motion(PlayerMotion motion){player_motion_=std::move(motion);}
    std::optional<Pose> player_spawn()const;
    bool water_at(Vec3 p)const;
    // 地面步速换算为球面移动速度，负值表示倒退。
    double ground_speed(Pose direction,double speed_mps)const noexcept;
    void set_bodies(const CombatGeometry& geometry){
        for(unsigned i=0;i<bodies_.size();++i)bodies_[i]=geometry.body(i);
    }
private:
    ActorMotionFacts motion_facts(const ActorRuntime& actor)const;
    bool move_reference(ActorRuntime& actor,double distance_m,bool avoid,bool slide);
    bool submit_motion(ActorRuntime& actor,const MotionStep& motion,double dt);
    void reference_vertical(ActorRuntime& actor,double dt);
    double body_radius(unsigned kind) const noexcept {
        return kind==NAUTILUS_PLAYER?config_.player_radius_m:bodies_[kind].radius;
    }
    // 物理后端按角色能力选择，不按网络身份；轻量动物仍使用参考移动器。
    bool uses_jolt(const ActorRuntime& actor)const noexcept{
        return bool(player_motion_)&&actor.present()&&actor.control&&actor.kind==NAUTILUS_PLAYER;
    }
    bool move_player(ActorRuntime& actor,Vec3 delta,double dt);
    PlayerMotion player_motion_;
    double max_body_radius() const noexcept;
    std::array<BodyProfile,3> bodies_;
    const Config& config_;
    SpatialSystem& spatial_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    const Planet& planet_;
};
}
