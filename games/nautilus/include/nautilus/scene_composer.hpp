#pragma once
#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
namespace nautilus {
struct ConfigChange;
using ActiveScenes=std::map<uint64_t,std::unique_ptr<SceneRuntime>>;
// 场景类型选择实际组合实现。宿主不拼装地形、运动、Jolt、战斗或生态系统。
class SceneComposer {
public:
    explicit SceneComposer(const PlanetTypes& types):types_(types){}
    std::unique_ptr<SceneRuntime> compose(const std::filesystem::path& root,SceneKind kind,const InstanceRecord& record,
        const PlanetRecord* planet,
        const ItemIds& ids,uint64_t tick,bool validate_only,const WorldEntities& entities)const;
    void set_sampler(nautilus_pose_sampler sampler,void* user)noexcept{sampler_=sampler;sampler_user_=user;}
    void bind_sampler(SceneRuntime& scene)const;
    nautilus_error enable_native_physics(ActiveScenes& scenes);
    bool uses_native_physics()const noexcept{return native_physics_;}
    void apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,const PlanetTypes& types,bool validate_only,ActiveScenes& scenes,const WorldDirectory& directory);
    nautilus_weather_state weather(const PlanetRecord& planet,uint64_t tick)const noexcept;
private:
    static std::unique_ptr<SurfaceScene> make_surface(const std::filesystem::path&,uint32_t seed,uint64_t planet,const PlanetType& type,
        const PlanetGeneration&,ItemIds ids={},SceneEntities entities={});
    const PlanetTypes& types_;
    bool native_physics_=false;
    nautilus_pose_sampler sampler_=nullptr;
    void* sampler_user_=nullptr;
};
}
