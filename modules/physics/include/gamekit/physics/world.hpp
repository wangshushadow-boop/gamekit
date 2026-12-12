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

struct WorldConfig {
    uint32_t body_capacity;
    double step_height_m=.22,ground_snap_m=.25,support_tolerance_m=.025;
};
// 快照由对应后端生成，只能用于同一场景且碰撞体集合不变的回滚。
struct Snapshot {
    virtual ~Snapshot()=default;
};
// 世界由宿主独占，位置和尺寸用米，速度用米/秒，上方向为单位向量。
class World {
public:
    virtual ~World()=default;
    virtual std::unique_ptr<const Snapshot> capture()const=0;
    virtual bool restore(const Snapshot& snapshot)=0;
    virtual void add_mesh(std::span<const Vector> vertices,std::span<const Triangle> triangles)=0;
    virtual uint32_t add_cylinder(Vector base,Vector up,double radius,double height)=0;
    virtual void add_box(Vector center,Vector up,Vector half_extent)=0;
    virtual uint32_t add_rigid_box(Vector center,Vector up,Vector forward,Vector half_extent,Motion motion,double mass,double friction)=0;
    virtual uint32_t add_rigid_character(Vector center,Vector up,double radius,double height,double support_depth)=0;
    virtual void move_kinematic(uint32_t body,Vector center,Vector up,Vector forward,double dt)=0;
    virtual BodyState body_state(uint32_t body)const=0;
    virtual bool support(uint32_t character,Support& out)const=0;
    virtual void set_character_up(uint32_t character,Vector up)=0;
    virtual void set_velocity(uint32_t body,Vector velocity)=0;
    virtual bool touching(uint32_t a,uint32_t b)const=0;
    virtual void simulate(double dt,int substeps)=0;
    virtual void remove(uint32_t body)=0;
    virtual void optimize()=0;
    virtual CharacterStep move(Vector foot,Vector up,double radius,double height,Vector velocity,
                       double dt,bool walk_on_ground)=0;
};
// 由根工程选择一个实现。调用方也可以直接注入自定义 World。
std::unique_ptr<World> make_world(const WorldConfig& config);
}
