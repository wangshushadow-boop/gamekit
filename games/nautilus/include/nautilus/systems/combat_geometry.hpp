#pragma once
#include "nautilus/actor/spatial_math.hpp"
#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <map>
#include <optional>
namespace YAML {class Node;}
namespace nautilus {
// 引擎只提供挂点仿射变换。业务层统一动画相位与米制几何，不依赖场景节点。
struct Segment {Vec3 a,b;};
struct Capsule {Segment axis;double radius;};
struct BladeProfile {Segment local;double radius;};
struct BodyProfile {double radius,height;};
struct ShieldProfile {Vec3 center,half;double phase;};
struct SocketFrame {Vec3 origin,x,y,z;};
Vec3 socket_point(const SocketFrame& frame,Vec3 p)noexcept;
bool valid_socket(const SocketFrame& frame)noexcept;
Capsule body_capsule(Vec3 ground,Vec3 up,double elevation,BodyProfile profile)noexcept;
std::optional<Vec3> segment_capsule(Segment path,Capsule capsule,double thickness=0)noexcept;
std::optional<double> ray_capsule(Segment path,Capsule capsule)noexcept; // 首次接触比例
std::optional<double> segment_box(Segment path,const SocketFrame& frame,const ShieldProfile& profile,double padding=0)noexcept;
double phase_at(double elapsed,double windup,double duration,double contact)noexcept;
double attack_pose_phase(const nautilus_attack_state& state,bool projectile,double contact) noexcept;
class CombatGeometry {
public:
    static CombatGeometry load(const std::filesystem::path& root);
    static CombatGeometry parse(const YAML::Node& node);
    const BladeProfile* blade(std::string_view id)const noexcept;
    const ShieldProfile* shield(std::string_view id)const noexcept;
    const Vec3* projectile_origin(std::string_view id)const noexcept;
    BodyProfile body(uint32_t kind)const noexcept{return bodies_[kind<3?kind:0];}
    double lateral_extent(bool include_shields)const noexcept;
    double contact_phase(std::string_view clip)const noexcept;
    double phase(std::string_view clip,double elapsed,double windup,double duration)const noexcept{
        return phase_at(elapsed,windup,duration,contact_phase(clip));
    }
    unsigned substeps=4;
    double charge_radius=.22,charge_height=.85,guard_height=.95;
private:
    std::array<BodyProfile,3> bodies_{{{.48,1.65},{.28,.65},{.48,1.65}}};
    std::map<std::string,BladeProfile,std::less<>> blades_;
    std::map<std::string,ShieldProfile,std::less<>> shields_;
    std::map<std::string,Vec3,std::less<>> projectile_origins_;
    std::map<std::string,double,std::less<>> phases_;
};
}
