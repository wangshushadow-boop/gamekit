#include "jolt_world.hpp"
#include "conversion.hpp"
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <algorithm>

namespace gamekit::physics::jolt {
BodyHandle JoltWorld::add_character(const CharacterConfig& config) {
    const auto& [center, up, shape, depth] = config;
    const double half_axis = shape.height * .5 - shape.radius;
    require(finite(center) && unit(up) && positive(shape.radius) && positive(half_axis) && finite(depth));
    require_capacity();

    JPH::CharacterSettings settings;
    settings.mShape = new JPH::CapsuleShape(float(half_axis), float(shape.radius));
    settings.mUp = vec(up);
    settings.mFriction = .5f;
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), float(depth));
    JPH::Ref<JPH::Character> actor = new JPH::Character(&settings, JPH::RVec3(vec(center)), rotation(up), 0, &system_);
    const auto id = actor->GetBodyID();
    characters_.emplace(id.GetIndex(), actor);
    actor->AddToPhysicsSystem();
    return track(id);
}

JPH::Character& JoltWorld::character(BodyHandle body) const {
    const auto it = characters_.find(resolve(body).GetIndex());
    require(it != characters_.end());
    return *it->second;
}

void JoltWorld::set_character_up(BodyHandle body, Vector up) {
    require(unit(up));
    auto& actor = character(body);
    actor.SetUp(vec(up));
    actor.SetRotation(rotation(up));
}

std::optional<Support> JoltWorld::support(BodyHandle body) const {
    const auto& actor = character(body);
    if (actor.GetGroundState() != JPH::CharacterBase::EGroundState::OnGround) return std::nullopt;
    const auto id = actor.GetGroundBodyID();
    if (id.IsInvalid()) return std::nullopt;
    const auto& slot = slots_[id.GetIndex()];
    // 只接受上次模拟时已经存在且仍然存活的支撑面。
    if (slot.id != id || slot.generation > last_step_revision_) return std::nullopt;
    const auto velocity = system_.GetBodyInterface().GetPointVelocity(id, actor.GetGroundPosition());
    return Support{handle(id.GetIndex(), slot.generation), vector(velocity)};
}

CharacterStep JoltWorld::move_character(const CharacterMove& request) {
    const auto& [foot, up, shape, velocity, dt, walk] = request;
    require(finite(foot) && unit(up) && positive(shape.radius) && positive(shape.height * .5) &&
            finite(velocity) && positive(dt));

    // 以脚底为原点。矮于直径时使用与角色等高的球体。
    const auto normal = vec(up).Normalized();
    const float half = float(shape.height * .5);
    const float radius = std::min(float(shape.radius), half);
    JPH::CharacterVirtualSettings settings;
    if (half > radius) settings.mShape = new JPH::CapsuleShape(half - radius, radius);
    else settings.mShape = new JPH::SphereShape(radius);
    settings.mShapeOffset = JPH::Vec3(0, half, 0);
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -radius);
    settings.mUp = normal;
    JPH::CharacterVirtual actor(&settings, JPH::RVec3(vec(foot)), rotation(up), 0, &system_);
    const auto broad = system_.GetDefaultBroadPhaseLayerFilter(0);
    const auto objects = system_.GetDefaultLayerFilter(0);
    actor.RefreshContacts(broad, objects, {}, {}, scratch_);

    JPH::CharacterVirtual::ExtendedUpdateSettings step;
    step.mWalkStairsStepUp = walk ? normal * float(config_.step_height_m) : JPH::Vec3::sZero();
    step.mStickToFloorStepDown = walk ? -normal * float(config_.ground_snap_m) : JPH::Vec3::sZero();
    actor.SetLinearVelocity(vec(velocity));
    actor.ExtendedUpdate(float(dt), JPH::Vec3::sZero(), step, broad, objects, {}, {}, scratch_);
    // 首次接触时脚底可能略高于网格表面。
    if (walk && !actor.IsSupported())
        actor.StickToFloor(step.mStickToFloorStepDown, broad, objects, {}, {}, scratch_);
    const bool ceiling = std::ranges::any_of(actor.GetActiveContacts(), [&](const auto& contact) {
        return contact.mHadCollision && contact.mContactNormal.Dot(normal) < -.5f;
    });
    return {vector(actor.GetPosition()), actor.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround, ceiling};
}
}
