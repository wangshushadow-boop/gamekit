#pragma once

#include "body.hpp"
#include "character.hpp"
#include "snapshot.hpp"
#include <atomic>
#include <memory>
#include <optional>
#include <stdexcept>

namespace gamekit::physics {
struct WorldConfig {
    std::uint32_t body_capacity;
    double step_height_m = .22;
    double ground_snap_m = .25;
    double support_tolerance_m = .025;
};

// 宿主独占世界并串行调用。长度用米，时间用秒，方向为单位向量。
class World {
public:
    virtual ~World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // 容量在创建时固定。调参从下一次扫掠或模拟起生效，快照只回滚物理状态。
    [[nodiscard]] virtual WorldConfig config() const = 0;
    [[nodiscard]] virtual bool validate_config(const WorldConfig&) const = 0;
    [[nodiscard]] virtual bool apply_config(WorldConfig) = 0;

    virtual BodyHandle add_mesh(const Mesh&) = 0;
    virtual BodyHandle add_box(const Box&) = 0;
    virtual BodyHandle add_cylinder(const Cylinder&) = 0;
    virtual BodyHandle add_rigid_box(const RigidBox&) = 0;
    virtual BodyHandle add_character(const CharacterConfig&) = 0;
    virtual void remove(BodyHandle body) = 0;

    virtual BodyState body_state(BodyHandle body) const = 0;
    virtual void set_velocity(BodyHandle body, Vector velocity) = 0;
    virtual void move_kinematic(BodyHandle body, const Pose& target, double dt) = 0;
    virtual bool touching(BodyHandle a, BodyHandle b) const = 0;

    virtual void set_character_up(BodyHandle character, Vector up) = 0;
    virtual std::optional<Support> support(BodyHandle character) const = 0;
    virtual CharacterStep move_character(const CharacterMove&) = 0;

    virtual void simulate(double dt, int substeps) = 0;
    virtual void optimize() = 0;
    virtual std::unique_ptr<const Snapshot> capture() const = 0;
    virtual bool restore(const Snapshot& snapshot) = 0;

protected:
    World() = default;

    // 后端持有槽位和代次，世界身份独立于内存地址和后端对象编号。
    BodyHandle handle(std::uint32_t slot, std::uint64_t generation) const noexcept {
        return {identity_, slot, generation};
    }
    std::uint32_t slot_of(BodyHandle body) const {
        if (body.owner_ != identity_) throw std::invalid_argument("foreign physics body");
        return body.slot_;
    }
    std::uint64_t identity() const noexcept { return identity_; }

private:
    inline static std::atomic<std::uint64_t> next_identity_{1};
    const std::uint64_t identity_ = next_identity_.fetch_add(1, std::memory_order_relaxed);
};

// 每个程序只链接一个后端工厂，也可直接注入 World 实例。
std::unique_ptr<World> make_world(const WorldConfig& config);
}
