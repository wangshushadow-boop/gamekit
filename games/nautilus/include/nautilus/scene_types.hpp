#pragma once
#include "nautilus/universe_types.hpp"
#include "gamekit/actor/runtime.hpp"
namespace nautilus {using gamekit::actor::ControllerKind;}
#include "nautilus/sphere.hpp"
#include <variant>
namespace nautilus {
struct InstanceAddress {
    uint64_t universe_id=0,instance_id=0;
    bool operator==(const InstanceAddress&)const=default;
};
enum class SceneKind:uint32_t {surface=0,space=1,interior=2,dungeon=3};
enum class InstanceActivity:uint32_t {on_demand=0,always=1};
// 星球使用球面位姿，宇宙、室内和副本使用实例局部米制坐标。
struct CartesianPose {
    Vec3 position{},forward{0,0,-1};
    bool valid()const noexcept{
        return std::abs(position.x)<=1e12&&std::abs(position.y)<=1e12&&std::abs(position.z)<=1e12&&valid_unit(forward);
    }
};
using ScenePlacement=std::variant<SurfacePose,CartesianPose>;
struct WorldDrop {std::string definition;uint32_t quantity;ScenePlacement placement;};
inline Vec3 spatial_position(const ScenePlacement& placement){
    if(auto* surface=std::get_if<SurfacePose>(&placement))return surface->pose.p;
    return std::get<CartesianPose>(placement).position;
}
inline bool valid_surface_placement(const SurfacePose& p)noexcept{
    const auto& m=p.motion;
    return valid_pose(p.pose)&&std::isfinite(m.height_m)&&m.height_m>=0&&m.height_m<=1e6&&
        std::isfinite(m.vertical_speed_mps)&&std::abs(m.vertical_speed_mps)<=1e6&&
        std::isfinite(m.support_offset_m)&&std::abs(m.support_offset_m)<=1e6;
}
struct SurfaceInstanceData {
    PlanetGeneration generation;
    std::optional<PlanetProgress> progress;
};
using InstanceData=std::variant<std::monostate,SurfaceInstanceData>;
inline bool valid_instance_data(SceneKind kind,const InstanceData& data)noexcept{
    return kind==SceneKind::surface?std::holds_alternative<SurfaceInstanceData>(data):
        (kind==SceneKind::space||kind==SceneKind::interior||kind==SceneKind::dungeon)&&std::holds_alternative<std::monostate>(data);
}
}
