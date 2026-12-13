#include "jolt_world.hpp"
#include "conversion.hpp"

namespace gamekit::physics::jolt {
namespace {
bool valid_world_config(const WorldConfig& config) {
    return config.body_capacity && config.body_capacity <= JPH::BodyID::cMaxBodyIndex &&
           finite(config.step_height_m) && config.step_height_m >= 0 &&
           finite(config.ground_snap_m) && config.ground_snap_m >= 0 &&
           finite(config.support_tolerance_m) && config.support_tolerance_m >= 0;
}
}

JoltWorld::JoltWorld(const WorldConfig& config) : config_(config), slots_(config.body_capacity) {
    pairs_.EnableCollision(0, 0);
    layers_.MapObjectToBroadPhaseLayer(0, JPH::BroadPhaseLayer(0));
    filter_.emplace(layers_, 1, pairs_, 1);
    system_.Init(config.body_capacity, 0, 1024, 256, layers_, *filter_, pairs_);
    system_.SetGravity(JPH::Vec3::sZero());
}

JoltWorld::~JoltWorld() {
    for (auto& [slot, actor] : characters_) actor->RemoveFromPhysicsSystem();
}

bool JoltWorld::validate_config(const WorldConfig& config) const {
    return config.body_capacity == config_.body_capacity && valid_world_config(config);
}

bool JoltWorld::apply_config(WorldConfig config) {
    if (!validate_config(config)) return false;
    config_ = config;
    return true;
}

void JoltWorld::simulate(double dt, int substeps) {
    require(positive(dt) && substeps > 0 && positive(dt / substeps));
    if (system_.Update(float(dt), substeps, &scratch_, &jobs_) != JPH::EPhysicsUpdateError::None)
        throw std::runtime_error("Jolt step failed");
    for (auto& [slot, actor] : characters_) actor->PostSimulation(float(config_.support_tolerance_m));
    last_step_revision_ = revision_;
    static_insertions_ = 0;
}

void JoltWorld::optimize() {
    system_.OptimizeBroadPhase();
    static_insertions_ = 0;
}
}

namespace gamekit::physics {
std::unique_ptr<World> make_world(const WorldConfig& config) {
    jolt::require(jolt::valid_world_config(config));
    jolt::initialize_runtime();
    return std::make_unique<jolt::JoltWorld>(config);
}
}
