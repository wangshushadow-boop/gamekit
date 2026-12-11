#include "nautilus/scene_composer.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <stdexcept>
namespace nautilus {
SceneComposer::SceneComposer(const std::filesystem::path& root){
    for(size_t i=0;i<climates_.size();++i)climates_[i]=load_planet_climate(root,static_cast<uint32_t>(i)+NAUTILUS_FOREST);
}
std::unique_ptr<SurfaceScene> SceneComposer::make_surface(const std::filesystem::path& root,uint32_t seed,uint64_t planet,uint32_t style,
    const PlanetGeneration& generation,std::shared_ptr<CharacterDomain> domain){
    return std::unique_ptr<SurfaceScene>(new SurfaceScene(root,seed,planet,style,generation,std::move(domain)));
}
std::unique_ptr<SceneRuntime> SceneComposer::compose(const std::filesystem::path& root,const SceneRecord& record,
    const PlanetRecord* planet,uint64_t owner,FacilityAccess access,const std::shared_ptr<CharacterDomain>& domain,
    uint64_t tick,bool validate_only)const{
    if(!valid_scene_data(record.kind,record.data))throw std::invalid_argument("场景类型与数据不一致");
    switch(record.kind){
        case SceneKind::surface:{
            if(!planet||planet->style<NAUTILUS_FOREST||planet->style>NAUTILUS_SNOW)return {};
            const auto& data=std::get<SurfaceSceneData>(record.data);
            const auto generation=data.progress||data.generation!=PlanetGeneration{}?data.generation:generation_defaults_[planet->style-NAUTILUS_FOREST];
            auto scene=make_surface(root,planet->seed,planet->id,planet->style,generation,
                validate_only?std::make_shared<CharacterDomain>(root,generation.world):domain);
            if(data.progress){
                auto progress=*data.progress;
                if(progress.saved_tick>tick)throw std::runtime_error("场景时间超前");
                if(!validate_only){
                    const auto elapsed=double(tick-progress.saved_tick)*.02;
                    for(auto& bush:progress.bushes)bush.ready=std::max(0.,bush.ready-elapsed);
                    for(auto& ready:progress.resource_ready)ready=std::max(0.,ready-elapsed);
                }
                if(!scene->restore_planet(progress))throw std::runtime_error("地表场景恢复失败");
            }
#ifdef NAUTILUS_PLANET_PHYSICS
            if(native_physics_&&!validate_only)scene->enable_planet_physics();
#endif
            apply_access(*scene,owner,access);
            scene->set_climate(climates_.at(planet->style-NAUTILUS_FOREST));scene->set_time(tick);
            bind_sampler(*scene);
            return scene;
        }
        // 尚未实现的场景只允许定义与挂载，不创建伪模拟或使用地表物理回退。
        case SceneKind::space:case SceneKind::interior:return {};
    }
    return {};
}
void SceneComposer::apply_access(SceneRuntime& runtime,uint64_t owner,FacilityAccess access)const noexcept{
    if(runtime.kind()==SceneKind::surface){
        auto& scene=static_cast<SurfaceScene&>(runtime);
        scene.set_planet_owner(owner);scene.set_facility_access(access);
    }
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
            auto candidate=make_surface(root,42,1,NAUTILUS_FOREST,next[0],std::make_shared<CharacterDomain>(root,next[0].world));
            for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),true);
            if(!validate_only)for(auto& [id,live]:scenes)if(live->kind()==SceneKind::surface)static_cast<SurfaceScene&>(*live).apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),false);
        }else{
            const auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            for(auto& defaults:next)defaults.actors=yaml;
            auto candidate=make_surface(root,42,1,NAUTILUS_FOREST,next[0],std::make_shared<CharacterDomain>(root,next[0].world));
        }
        if(!validate_only)generation_defaults_=std::move(next);
        return;
    }
    constexpr const char* styles[]={"forest","ocean","desert","snow"};
    for(uint32_t i=0;i<climates_.size();++i){
        if(path=="templates/planet/"+std::string(styles[i])+".yaml"){
            auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            auto next=generation_defaults_[i];next.terrain=yaml;
            auto candidate=make_surface(root,42,1,i+NAUTILUS_FOREST,next,std::make_shared<CharacterDomain>(root,next.world));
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
