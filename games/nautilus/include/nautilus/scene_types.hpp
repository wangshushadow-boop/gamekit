#pragma once
#include "nautilus/universe_types.hpp"
#include "nautilus/actor/controller_kind.hpp"
#include "nautilus/sphere.hpp"
#include <variant>
namespace nautilus {
struct SceneAddress {
    uint64_t universe_id=0,scene_id=0;
    bool operator==(const SceneAddress&)const=default;
};
enum class SceneKind:uint32_t {surface=0,space=1,interior=2};
enum class SceneActivity:uint32_t {on_demand=0,always=1};
// 类型化的场景位置与持久数据。只定义真正实现的地表模拟数据，
// 后续三维场景新增自己的坐标/进度类型，不把球面约束传播给宿主。
using ScenePlacement=std::variant<SurfacePose>;
inline bool valid_surface_placement(const SurfacePose& p)noexcept{
    const auto& m=p.motion;
    return valid_pose(p.pose)&&std::isfinite(m.height_m)&&m.height_m>=0&&m.height_m<=1e6&&
        std::isfinite(m.vertical_speed_mps)&&std::abs(m.vertical_speed_mps)<=1e6&&
        std::isfinite(m.support_offset_m)&&std::abs(m.support_offset_m)<=1e6;
}
struct SurfaceSceneData {
    PlanetGeneration generation;
    std::optional<PlanetProgress> progress;
};
using SceneData=std::variant<std::monostate,SurfaceSceneData>;
inline bool valid_scene_data(SceneKind kind,const SceneData& data)noexcept{
    return kind==SceneKind::surface?std::holds_alternative<SurfaceSceneData>(data):
        (kind==SceneKind::space||kind==SceneKind::interior)&&std::holds_alternative<std::monostate>(data);
}
}
