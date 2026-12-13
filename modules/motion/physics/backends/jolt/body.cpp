#include "jolt_world.hpp"
#include "conversion.hpp"
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <algorithm>
#include <utility>

namespace gamekit::physics::jolt {
namespace {
bool valid_extent(Vector v) {
    return positive(v.x) && positive(v.y) && positive(v.z);
}

JPH::Quat orientation(const Pose& pose) {
    require(finite(pose.center) && unit(pose.up) && unit(pose.forward));
    const auto y = vec(pose.up).Normalized();
    const auto cross = y.Cross(vec(pose.forward));
    require(cross.LengthSq() > 1.e-8f);
    const auto x = cross.Normalized();
    const auto z = x.Cross(y);
    return JPH::Mat44(JPH::Vec4(x, 0), JPH::Vec4(y, 0), JPH::Vec4(z, 0), JPH::Vec3::sZero()).GetQuaternion();
}
}

void JoltWorld::require_capacity() const {
    if (system_.GetNumBodies() >= config_.body_capacity)
        throw std::runtime_error("physics body capacity exceeded");
}

JPH::BodyID JoltWorld::resolve(BodyHandle body) const {
    const auto index = slot_of(body);
    require(index < slots_.size());
    const auto& slot = slots_[index];
    require(!slot.id.IsInvalid() && body == handle(index, slot.generation));
    return slot.id;
}

BodyHandle JoltWorld::track(JPH::BodyID id) {
    // 用结构版本作代次，避免后端短序号循环后旧句柄重新生效。
    const auto index = id.GetIndex();
    slots_[index] = {id, ++revision_};
    return handle(index, revision_);
}

BodyHandle JoltWorld::add(const JPH::BodyCreationSettings& settings, JPH::EActivation activation) {
    require_capacity();
    const auto id = system_.GetBodyInterface().CreateAndAddBody(settings, activation);
    if (id.IsInvalid()) throw std::runtime_error("physics body capacity exceeded");
    return track(id);
}

BodyHandle JoltWorld::add_static(const JPH::Shape* shape, JPH::RVec3 position, JPH::Quat rotation) {
    JPH::BodyCreationSettings settings(shape, position, rotation, JPH::EMotionType::Static, 0);
    // 仅做扫掠的世界不会调用 Update，定期回收频繁增删静态碰撞体产生的宽相树节点。
    if (static_insertions_ >= 64) optimize();
    const auto body = add(settings, JPH::EActivation::DontActivate);
    ++static_insertions_;
    return body;
}

BodyHandle JoltWorld::add_mesh(const Mesh& mesh) {
    require(!mesh.vertices.empty() && !mesh.triangles.empty());
    JPH::VertexList vertices;
    vertices.reserve(mesh.vertices.size());
    for (auto v : mesh.vertices) {
        require(finite(v));
        vertices.emplace_back(float(v.x), float(v.y), float(v.z));
    }
    JPH::IndexedTriangleList triangles;
    triangles.reserve(mesh.triangles.size());
    for (const auto& t : mesh.triangles) {
        for (auto i : t) require(i < vertices.size());
        triangles.emplace_back(t[0], t[1], t[2], 0);
    }
    auto shape = JPH::MeshShapeSettings(std::move(vertices), std::move(triangles)).Create();
    if (shape.HasError()) throw std::invalid_argument(shape.GetError().c_str());
    return add_static(shape.Get(), JPH::RVec3::sZero(), JPH::Quat::sIdentity());
}

BodyHandle JoltWorld::add_box(const Box& box) {
    require(finite(box.center) && unit(box.up) && valid_extent(box.half_extent));
    return add_static(new JPH::BoxShape(vec(box.half_extent), 0), JPH::RVec3(vec(box.center)), rotation(box.up));
}

BodyHandle JoltWorld::add_cylinder(const Cylinder& cylinder) {
    const auto& [base, up, radius, height] = cylinder;
    require(finite(base) && unit(up) && positive(radius) && positive(height * .5));
    const float half = float(height * .5);
    return add_static(new JPH::CylinderShape(half, float(radius), 0),
                      JPH::RVec3(vec(base) + vec(up) * half), rotation(up));
}

BodyHandle JoltWorld::add_rigid_box(const RigidBox& box) {
    const auto& [pose, extent, motion, mass, friction] = box;
    require(valid_extent(extent) && finite(friction) && friction >= 0 && finite(mass) &&
            ((motion == Motion::dynamic && positive(mass)) || (motion == Motion::kinematic && mass >= 0)));
    const auto type = motion == Motion::dynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Kinematic;
    const auto axes = orientation(pose);
    const auto bevel = std::min(.05f, vec(extent).ReduceMin() * .5f);
    JPH::BodyCreationSettings settings(new JPH::BoxShape(vec(extent), bevel),
                                       JPH::RVec3(vec(pose.center)), axes, type, 0);
    settings.mFriction = float(friction);
    if (motion == Motion::dynamic) {
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = float(mass);
    }
    return add(settings, JPH::EActivation::Activate);
}

void JoltWorld::remove(BodyHandle body) {
    const auto id = resolve(body);
    if (auto it = characters_.find(id.GetIndex()); it != characters_.end()) {
        it->second->RemoveFromPhysicsSystem();
        characters_.erase(it);
    } else {
        auto& bodies = system_.GetBodyInterface();
        bodies.RemoveBody(id);
        bodies.DestroyBody(id);
    }
    slots_[id.GetIndex()] = {};
    ++revision_;
}

BodyState JoltWorld::body_state(BodyHandle body) const {
    const auto id = resolve(body);
    const auto& bodies = system_.GetBodyInterface();
    return {vector(bodies.GetPosition(id)), vector(bodies.GetLinearVelocity(id))};
}

void JoltWorld::move_kinematic(BodyHandle body, const Pose& target, double dt) {
    const auto id = resolve(body);
    auto& bodies = system_.GetBodyInterface();
    require(positive(dt) && bodies.GetMotionType(id) == JPH::EMotionType::Kinematic);
    const auto axes = orientation(target);
    bodies.MoveKinematic(id, JPH::RVec3(vec(target.center)), axes, float(dt));
}

void JoltWorld::set_velocity(BodyHandle body, Vector velocity) {
    const auto id = resolve(body);
    auto& bodies = system_.GetBodyInterface();
    require(finite(velocity) && bodies.GetMotionType(id) != JPH::EMotionType::Static);
    bodies.SetLinearVelocity(id, vec(velocity));
}

bool JoltWorld::touching(BodyHandle a, BodyHandle b) const {
    const auto first = resolve(a);
    const auto second = resolve(b);
    if (slots_[first.GetIndex()].generation > last_step_revision_ ||
        slots_[second.GetIndex()].generation > last_step_revision_) return false;
    return system_.WereBodiesInContact(first, second);
}
}
