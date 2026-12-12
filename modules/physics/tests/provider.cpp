#include "gamekit/physics/world.hpp"
#include <stdexcept>

namespace gamekit::physics {
namespace {
// 只实现示例使用的单刚体匀速运动，独立验证工厂替换，无需 Jolt。
class LinearWorld final : public World {
    struct Saved final : Snapshot {
        BodyHandle id;
        BodyState body;
    };
    BodyHandle id_;
    BodyState body_{};

    void check(BodyHandle body) const {
        if (body == BodyHandle{} || body != id_) throw std::invalid_argument("invalid linear body");
    }
    [[noreturn]] static void unsupported() { throw std::logic_error("outside linear test scene"); }

public:
    std::unique_ptr<const Snapshot> capture() const override {
        check(id_);
        auto state = std::make_unique<Saved>();
        state->id = id_;
        state->body = body_;
        return state;
    }
    bool restore(const Snapshot& state) override {
        const auto* saved = dynamic_cast<const Saved*>(&state);
        if (!saved || saved->id != id_) return false;
        body_ = saved->body;
        return true;
    }
    BodyHandle add_rigid_box(const RigidBox& box) override {
        if (id_ != BodyHandle{}) unsupported();
        body_.position = box.pose.center;
        id_ = handle(0, 1);
        return id_;
    }
    BodyState body_state(BodyHandle body) const override { check(body); return body_; }
    void set_velocity(BodyHandle body, Vector v) override { check(body); body_.velocity = v; }
    void simulate(double dt, int) override {
        body_.position.x += body_.velocity.x * dt;
        body_.position.y += body_.velocity.y * dt;
        body_.position.z += body_.velocity.z * dt;
    }
    BodyHandle add_mesh(const Mesh&) override { unsupported(); }
    BodyHandle add_cylinder(const Cylinder&) override { unsupported(); }
    BodyHandle add_box(const Box&) override { unsupported(); }
    BodyHandle add_character(const CharacterConfig&) override { unsupported(); }
    void move_kinematic(BodyHandle, const Pose&, double) override { unsupported(); }
    std::optional<Support> support(BodyHandle) const override { unsupported(); }
    void set_character_up(BodyHandle, Vector) override { unsupported(); }
    bool touching(BodyHandle, BodyHandle) const override { unsupported(); }
    void remove(BodyHandle) override { unsupported(); }
    void optimize() override { unsupported(); }
    CharacterStep move_character(const CharacterMove&) override { unsupported(); }
};
}

std::unique_ptr<World> make_world(const WorldConfig&) { return std::make_unique<LinearWorld>(); }
}
