#include "gamekit/growth/growth.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/scene_composer.hpp"
#include "nautilus/ecs/world/cartesian_scene.hpp"
#include <yaml-cpp/yaml.h>
#include <stdexcept>
namespace nautilus {
SceneComposer::SceneComposer(const std::filesystem::path& root){
    for(size_t i=0;i<climates_.size();++i)climates_[i]=load_planet_climate(root,static_cast<uint32_t>(i)+NAUTILUS_FOREST);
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
void SceneComposer::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only,
    ActiveScenes& scenes,const WorldDirectory& directory){
    if(path=="world.yaml"||path=="templates/combat/actors.yaml"){
        auto next=generation_defaults_;
        if(path=="world.yaml"){
            const auto docs=YAML::LoadAllFromFile((root/path).string());
            if(docs.size()!=1)throw std::runtime_error("世界配置格式错误");
            const auto yaml=YAML::Dump(docs[0]);
            const auto selected=planet_world_settings(root/path);
            for(auto& defaults:next)defaults.world=selected;
            auto candidate=make_surface(root,42,1,NAUTILUS_FOREST,next[0]);
            for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),true);
            if(!validate_only)for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),false);
        }else{
            const auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            for(auto& defaults:next)defaults.actors=yaml;
            auto candidate=make_surface(root,42,1,NAUTILUS_FOREST,next[0]);
        }
        if(!validate_only)generation_defaults_=std::move(next);
        return;
    }
    constexpr const char* styles[]={"forest","ocean","desert","snow"};
    for(uint32_t i=0;i<climates_.size();++i){
        if(path=="templates/planet/"+std::string(styles[i])+".yaml"){
            auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            auto next=generation_defaults_[i];next.terrain=yaml;
            auto candidate=make_surface(root,42,1,i+NAUTILUS_FOREST,next);
            if(!validate_only)generation_defaults_[i]=std::move(next);
            return;
        }
        if(path!="templates/climate/"+std::string(styles[i])+".yaml")continue;
        auto next=load_planet_climate(root,i+NAUTILUS_FOREST);
        if(!validate_only){
            for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)if(directory.planets().at(directory.mounts().at(id).planet_id).style==i+NAUTILUS_FOREST)static_cast<SurfaceScene&>(*live).set_climate(next);
            climates_[i]=std::move(next);
        }
        return;
    }
    if(path=="templates/combat/actions.yaml"||path=="templates/combat/weapons.yaml"||path=="templates/combat/geometry.yaml"){
        const auto docs=YAML::LoadAllFromFile((root/path).string());
        if(docs.size()!=1)throw std::runtime_error("需要一个战斗配置文档");
        const auto domain=path=="templates/combat/actions.yaml"?NAUTILUS_TUNING_ACTIONS:
            path=="templates/combat/weapons.yaml"?NAUTILUS_TUNING_WEAPONS:NAUTILUS_TUNING_GEOMETRY;
        const auto yaml=YAML::Dump(docs.front());
        for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_tuning(domain,yaml.c_str(),true);
        if(!validate_only)for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_tuning(domain,yaml.c_str(),false);
    }else{
        for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_rules(root,path,true);
        if(!validate_only)for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_rules(root,path,false);
    }
}
}
