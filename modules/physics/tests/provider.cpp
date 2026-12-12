// 独立消费者用简单的匀速世界运行同一份 demo，验证无需链接 Jolt 即可替换后端。
#include "gamekit/physics/world.hpp"
#include <stdexcept>

namespace gamekit::physics {
namespace {
class LinearWorld final : public World {
    struct Saved final : Snapshot {
        BodyState body;
    };
    BodyState body{};
    [[noreturn]] static void unsupported(){throw std::logic_error("outside linear test scene");}
public:
    std::unique_ptr<const Snapshot> capture() const override {
        auto state=std::make_unique<Saved>();
        state->body=body;
        return state;
    }
    bool restore(const Snapshot& state) override {
        const auto* saved=dynamic_cast<const Saved*>(&state);
        if(!saved)return false;
        body=saved->body;
        return true;
    }
    uint32_t add_rigid_box(Vector center,Vector,Vector,Vector,Motion,double,double) override {
        body={center,{}};
        return 1;
    }
    BodyState body_state(uint32_t) const override {return body;}
    void set_velocity(uint32_t,Vector v) override {body.velocity=v;}
    void simulate(double dt,int) override {
        body.position.x+=body.velocity.x*dt;
        body.position.y+=body.velocity.y*dt;
        body.position.z+=body.velocity.z*dt;
    }
    void add_mesh(std::span<const Vector>,std::span<const Triangle>) override {unsupported();}
    uint32_t add_cylinder(Vector,Vector,double,double) override {unsupported();}
    void add_box(Vector,Vector,Vector) override {unsupported();}
    uint32_t add_rigid_character(Vector,Vector,double,double,double) override {unsupported();}
    void move_kinematic(uint32_t,Vector,Vector,Vector,double) override {unsupported();}
    bool support(uint32_t,Support&) const override {unsupported();}
    void set_character_up(uint32_t,Vector) override {unsupported();}
    bool touching(uint32_t,uint32_t) const override {unsupported();}
    void remove(uint32_t) override {unsupported();}
    void optimize() override {unsupported();}
    CharacterStep move(Vector,Vector,double,double,Vector,double,bool) override {unsupported();}
};
}
std::unique_ptr<World> make_world(const WorldConfig&){return std::make_unique<LinearWorld>();}
}
