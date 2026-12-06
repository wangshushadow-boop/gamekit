#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace gamekit::physics {
struct Vector { double x,y,z; };
using Triangle=std::array<uint32_t,3>;
struct CharacterStep { Vector foot; bool grounded,hit_ceiling; };
enum class Motion { kinematic,dynamic };
struct BodyState {Vector position,velocity;};
struct Support {uint32_t body; Vector velocity;};

// 每个实例拥有独立碰撞世界。位置和尺寸用米，速度用米/秒，上方向为单位向量。
class World {
public:
    explicit World(uint32_t body_capacity);
    ~World();
    void add_mesh(std::span<const Vector> vertices,std::span<const Triangle> triangles);
    uint32_t add_cylinder(Vector base,Vector up,double radius,double height);
    void add_box(Vector center,Vector up,Vector half_extent);
    uint32_t add_rigid_box(Vector center,Vector up,Vector forward,Vector half_extent,Motion motion,double mass,double friction);
    uint32_t add_rigid_character(Vector center,Vector up,double radius,double height,double support_depth);
    void move_kinematic(uint32_t body,Vector center,Vector up,Vector forward,double dt);
    BodyState body_state(uint32_t body)const;
    bool support(uint32_t character,Support& out)const;
    void set_character_up(uint32_t character,Vector up);
    void set_velocity(uint32_t body,Vector velocity);
    bool touching(uint32_t a,uint32_t b)const;
    void simulate(double dt,int substeps);
    void remove(uint32_t body);
    void optimize();
    CharacterStep move(Vector foot,Vector up,double radius,double height,Vector velocity,
                       double dt,bool walk_on_ground);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
