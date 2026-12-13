#pragma once

#include "gamekit/physics/world.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/Character.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <map>
#include <vector>

namespace gamekit::physics::jolt {
void initialize_runtime();

class JoltWorld final : public World {
public:
    explicit JoltWorld(const WorldConfig& config);
    ~JoltWorld() override;

    [[nodiscard]] WorldConfig config() const override { return config_; }
    [[nodiscard]] bool validate_config(const WorldConfig&) const override;
    [[nodiscard]] bool apply_config(WorldConfig) override;

    BodyHandle add_mesh(const Mesh&) override;
    BodyHandle add_box(const Box&) override;
    BodyHandle add_cylinder(const Cylinder&) override;
    BodyHandle add_rigid_box(const RigidBox&) override;
    BodyHandle add_character(const CharacterConfig&) override;
    void remove(BodyHandle body) override;

    BodyState body_state(BodyHandle body) const override;
    void set_velocity(BodyHandle body, Vector velocity) override;
    void move_kinematic(BodyHandle body, const Pose& target, double dt) override;
    bool touching(BodyHandle a, BodyHandle b) const override;

    void set_character_up(BodyHandle character, Vector up) override;
    std::optional<Support> support(BodyHandle character) const override;
    CharacterStep move_character(const CharacterMove&) override;

    void simulate(double dt, int substeps) override;
    void optimize() override;
    std::unique_ptr<const Snapshot> capture() const override;
    bool restore(const Snapshot& snapshot) override;

private:
    struct Slot {
        JPH::BodyID id;
        std::uint64_t generation = 0;
    };

    void require_capacity() const;
    JPH::BodyID resolve(BodyHandle body) const;
    BodyHandle track(JPH::BodyID id);
    BodyHandle add_static(const JPH::Shape* shape, JPH::RVec3 position, JPH::Quat rotation);
    BodyHandle add(const JPH::BodyCreationSettings& settings, JPH::EActivation activation);
    JPH::Character& character(BodyHandle body) const;

    WorldConfig config_;
    std::vector<Slot> slots_;
    std::uint64_t revision_ = 0;
    std::uint64_t last_step_revision_ = 0;
    unsigned static_insertions_ = 0;
    JPH::ObjectLayerPairFilterTable pairs_{1};
    JPH::BroadPhaseLayerInterfaceTable layers_{1, 1};
    std::optional<JPH::ObjectVsBroadPhaseLayerFilterTable> filter_;
    JPH::TempAllocatorImpl scratch_{4 * 1024 * 1024};
    JPH::PhysicsSystem system_;
    JPH::JobSystemSingleThreaded jobs_{128};
    std::map<std::uint32_t, JPH::Ref<JPH::Character>> characters_;
};
}
