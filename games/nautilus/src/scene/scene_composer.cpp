#include "nautilus/rules/config_document.hpp"
#include "gamekit/growth/growth.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/scene_composer.hpp"
#include "nautilus/ecs/world/cartesian_scene.hpp"
#include <yaml-cpp/yaml.h>
#include <stdexcept>
#include <algorithm>
namespace nautilus {
namespace {
PlanetGeneration generation_defaults(const std::filesystem::path& root,const PlanetType& type){
    return {planet_world_settings(root),type.actors,type.terrain,type.ecosystem};
}
}
std::unique_ptr<SurfaceScene> SceneComposer::make_surface(const std::filesystem::path& root,uint32_t seed,uint64_t planet,const PlanetType& type,
    const PlanetGeneration& generation,ItemIds ids,SceneEntities entities){
    return std::unique_ptr<SurfaceScene>(new SurfaceScene(root,seed,planet,type,generation,std::move(ids),std::move(entities)));
}
std::unique_ptr<SceneRuntime> SceneComposer::compose(const std::filesystem::path& root,SceneKind kind,const InstanceRecord& record,
    const PlanetRecord* planet,const ItemIds& ids,
    uint64_t tick,bool validate_only,const WorldEntities& entities)const{
    if(!valid_instance_data(kind,record.data))throw std::invalid_argument("场景类型与数据不一致");
    switch(kind){
        case SceneKind::surface:{
            if(!planet)return {};
            const auto& type=types_.at(planet->planet_type_id);
            const auto& data=std::get<SurfaceInstanceData>(record.data);
            // 已生成场景只从快照恢复地形、生态和出生列表。气候始终取当前类型定义。
            auto generation=data.generation;
            if(generation.world.empty()){
                generation=generation_defaults(root,type);
                if(!data.generation.actors.empty())generation.actors=data.generation.actors;
            }
            // 校验只使用临时编号序列，不消耗正式世界的实例编号。
            auto sequence=ids;
            if(validate_only){
                sequence=std::make_shared<gamekit::inventory::ItemIdSequence>();
                if(!sequence->initialize(ids->next()))throw std::runtime_error("实例编号水位无效");
            }
            SceneEntities scope(validate_only?std::make_shared<EntityRegistry>():entities,record.id,
                data.progress?&*data.progress:nullptr);
            auto scene=make_surface(root,planet->seed,planet->id,type,generation,std::move(sequence),scope);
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
            scene->set_time(tick);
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
    return weather_at(types_.at(planet.planet_type_id).climate,planet.seed,planet.id,tick).state;
}
void SceneComposer::apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& profile,
    const PlanetTypes& types,bool validate_only,ActiveScenes& scenes,const WorldDirectory& directory){
    const bool definitions=change.changed("world.types");
    if(validate_only&&definitions){
        for(const auto& [id,p]:directory.planets()){
            const auto type=types.find(p.planet_type_id);
            if(type==types.end())throw std::invalid_argument("不能删除已有星球使用的类型");
            if(type->second.style!=types_.at(p.planet_type_id).style)
                throw std::invalid_argument("已有星球的外观预设需要重启客户端和宿主后变更");
        }
    }
    if(validate_only){
        const bool generation=change.changed("world.environment")||change.changed("world.spawns")||
            change.changed("motion.physics")||change.changed("trade.economy.defaults");
        const bool profiles=definitions||change.changed("world.terrain")||change.changed("world.ecosystems");
        // 在发布之前装配新地表，验证候选采集点与角色出生规则能共同成立。
        if(generation||profiles){
            for(const auto& [id,type]:types){
                const auto old=types_.find(id);
                if(generation||old==types_.end()||old->second.terrain!=type.terrain||
                   old->second.ecosystem!=type.ecosystem||old->second.actors!=type.actors)
                    make_surface(root,42,1,type,generation_defaults(root,type));
            }
        }else if((change.category=="battle"||change.category=="behavior"||change.category=="runtime")&&
                 std::none_of(scenes.begin(),scenes.end(),[](const auto& row){return row.second->kind()==SceneKind::surface;})){
            const auto& type=types.begin()->second;
            make_surface(root,42,1,type,generation_defaults(root,type));
        }
    }
    const bool climate=definitions||change.changed("world.weather");
    for(auto& [id,live]:scenes){
        if(live->kind()!=SceneKind::surface)continue;
        auto& scene=static_cast<SurfaceScene&>(*live);
        scene.apply_rules(root,change,profile,validate_only);
        if(!validate_only&&climate){
            const auto& planet=directory.planets().at(directory.mounts().at(id).planet_id);
            scene.set_climate(types.at(planet.planet_type_id).climate);
        }
    }
}
}
