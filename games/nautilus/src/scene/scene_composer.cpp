#include "nautilus/rules/config_document.hpp"
#include "gamekit/growth/growth.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/scene_composer.hpp"
#include "nautilus/ecs/world/cartesian_scene.hpp"
#include <yaml-cpp/yaml.h>
#include <stdexcept>
#include <algorithm>
namespace nautilus {
static constexpr const char* styles[]={"forest","ocean","desert","snow"};
SceneComposer::SceneComposer(const std::filesystem::path& root){
    const auto world=planet_world_settings(root);
    const auto actors=YAML::Dump(load_section(root,"runtime.spawn.actors"));
    for(size_t i=0;i<climates_.size();++i){
        climates_[i]=load_planet_climate(root,static_cast<uint32_t>(i)+NAUTILUS_FOREST);
        generation_defaults_[i]={world,YAML::Dump(load_section(root,std::string("world.terrain.")+styles[i])),actors};
    }
}
std::unique_ptr<SurfaceScene> SceneComposer::make_surface(const std::filesystem::path& root,uint32_t seed,uint64_t planet,uint32_t style,
    const PlanetGeneration& generation,ItemIds ids,SceneEntities entities){
    return std::unique_ptr<SurfaceScene>(new SurfaceScene(root,seed,planet,style,generation,std::move(ids),std::move(entities)));
}
std::unique_ptr<SceneRuntime> SceneComposer::compose(const std::filesystem::path& root,SceneKind kind,const InstanceRecord& record,
    const PlanetRecord* planet,const ItemIds& ids,
    uint64_t tick,bool validate_only,const WorldEntities& entities)const{
    if(!valid_instance_data(kind,record.data))throw std::invalid_argument("场景类型与数据不一致");
    switch(kind){
        case SceneKind::surface:{
            if(!planet||planet->style<NAUTILUS_FOREST||planet->style>NAUTILUS_SNOW)return {};
            const auto& data=std::get<SurfaceInstanceData>(record.data);
            const auto generation=data.progress||data.generation!=PlanetGeneration{}?data.generation:generation_defaults_[planet->style-NAUTILUS_FOREST];
            // 校验只使用临时编号序列，不消耗正式世界的实例编号。
            auto sequence=ids;
            if(validate_only){
                sequence=std::make_shared<gamekit::inventory::ItemIdSequence>();
                if(!sequence->initialize(ids->next()))throw std::runtime_error("实例编号水位无效");
            }
            SceneEntities scope(validate_only?std::make_shared<EntityRegistry>():entities,record.id,
                data.progress?&*data.progress:nullptr);
            auto scene=make_surface(root,planet->seed,planet->id,planet->style,generation,std::move(sequence),scope);
            scope.validate();
            if(data.progress){
                auto progress=*data.progress;
                if(progress.saved_tick>tick)throw std::runtime_error("场景时间超前");
                if(!validate_only){
                    const auto elapsed=double(tick-progress.saved_tick)*motion_step_s;
                    for(auto& bush:progress.bushes)bush.ready=gamekit::growth::advance(bush.ready,{elapsed});
                    for(auto& ready:progress.resource_ready)ready=gamekit::growth::advance(ready,{elapsed});
                }
                if(!scene->restore_planet(progress))throw std::runtime_error("地表场景恢复失败");
            }
#ifdef NAUTILUS_PLANET_PHYSICS
            if(native_physics_&&!validate_only)scene->enable_planet_physics();
#endif
            scene->set_climate(climates_.at(planet->style-NAUTILUS_FOREST));scene->set_time(tick);
            bind_sampler(*scene);
            return scene;
        }
        case SceneKind::space:case SceneKind::interior:case SceneKind::dungeon:
            return make_cartesian_scene(kind,root,ids);
    }
    return {};
}
void SceneComposer::bind_sampler(SceneRuntime& runtime)const{
    if(runtime.kind()==SceneKind::surface){
        auto& scene=static_cast<SurfaceScene&>(runtime);
        scene.set_pose_sampler(sampler_,sampler_user_);
        if(sampler_)scene.validate_pose_sampler();
    }
}
nautilus_error SceneComposer::enable_native_physics(ActiveScenes& scenes){
#ifdef NAUTILUS_PLANET_PHYSICS
    if(!native_physics_)for(auto& [id,scene]:scenes)if(scene->kind()==SceneKind::surface)
        static_cast<SurfaceScene&>(*scene).enable_planet_physics();
    native_physics_=true;return NAUTILUS_OK;
#else
    return NAUTILUS_DENIED;
#endif
}
nautilus_weather_state SceneComposer::weather(const PlanetRecord& planet,uint64_t tick)const noexcept{
    return weather_at(climates_[planet.style-NAUTILUS_FOREST],planet.seed,planet.id,tick).state;
}
void SceneComposer::apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& profile,
    bool validate_only,ActiveScenes& scenes,const WorldDirectory& directory){
    auto defaults=generation_defaults_;
    auto climates=climates_;
    const bool world=change.changed("world.environment")||change.changed("runtime.spawn.population")||
        change.changed("motion.physics")||change.changed("trade.economy.defaults");
    const bool actors=change.changed("runtime.spawn.actors");
    for(size_t i=0;i<defaults.size();++i){
        const auto style=static_cast<uint32_t>(NAUTILUS_FOREST+i);
        const auto terrain=std::string("world.terrain.")+styles[i];
        if(world)defaults[i].world=planet_world_settings(root);
        if(actors)defaults[i].actors=YAML::Dump(load_section(root,"runtime.spawn.actors"));
        if(change.changed(terrain))defaults[i].terrain=YAML::Dump(load_section(root,terrain));
        if(validate_only&&defaults[i]!=generation_defaults_[i])make_surface(root,42,1,style,defaults[i]);
        if(change.changed(std::string("world.weather.")+styles[i]))climates[i]=load_planet_climate(root,style);
    }
    // 只剩太空或室内玩家时，同样校验尚未驻留的地表专用规则。
    if(validate_only&&(change.category=="battle"||change.category=="behavior"||change.category=="runtime")&&
       std::none_of(scenes.begin(),scenes.end(),[](const auto& row){return row.second->kind()==SceneKind::surface;}))
        make_surface(root,42,1,NAUTILUS_FOREST,defaults.front());
    for(auto& [id,live]:scenes){
        if(live->kind()!=SceneKind::surface)continue;
        auto& scene=static_cast<SurfaceScene&>(*live);
        scene.apply_rules(root,change,profile,validate_only);
        const auto i=directory.planets().at(directory.mounts().at(id).planet_id).style-NAUTILUS_FOREST;
        if(!validate_only&&change.changed(std::string("world.weather.")+styles[i]))scene.set_climate(climates[i]);
    }
    if(!validate_only){
        generation_defaults_=std::move(defaults);
        climates_=std::move(climates);
    }
}
}
