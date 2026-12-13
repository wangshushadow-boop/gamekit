#pragma once
#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/ecs/world/world_directory.hpp"
namespace nautilus {
struct ConfigChange;
using ActiveScenes=std::map<uint64_t,std::unique_ptr<SceneRuntime>>;
// 场景类型选择实际组合实现。宿主不拼装地形、运动、Jolt、战斗或生态系统。
class SceneComposer {
public:
    explicit SceneComposer(const std::filesystem::path& root);
    std::unique_ptr<SceneRuntime> compose(const std::filesystem::path& root,SceneKind kind,const InstanceRecord& record,
        const PlanetRecord* planet,
        const ItemIds& ids,uint64_t tick,bool validate_only,const WorldEntities& entities)const;
    void set_sampler(nautilus_pose_sampler sampler,void* user)noexcept{sampler_=sampler;sampler_user_=user;}
    void bind_sampler(SceneRuntime& scene)const;
    nautilus_error enable_native_physics(ActiveScenes& scenes);
    bool uses_native_physics()const noexcept{return native_physics_;}
    void apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only,ActiveScenes& scenes,const WorldDirectory& directory);
    nautilus_weather_state weather(const PlanetRecord& planet,uint64_t tick)const noexcept;
    const auto& generation_defaults()const noexcept{return generation_defaults_;}
    void set_generation_defaults(std::array<PlanetGeneration,4> defaults){generation_defaults_=std::move(defaults);}
private:
    static std::unique_ptr<SurfaceScene> make_surface(const std::filesystem::path&,uint32_t seed,uint64_t planet,uint32_t style,
        const PlanetGeneration&,ItemIds ids={},SceneEntities entities={});
    std::array<ClimateTemplate,4> climates_;
    std::array<PlanetGeneration,4> generation_defaults_;
    bool native_physics_=false;
    nautilus_pose_sampler sampler_=nullptr;
    void* sampler_user_=nullptr;
};
}
