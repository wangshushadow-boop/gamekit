#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
YAML::Node WorldServices::save()const{
    YAML::Node out;
    out["professions"]=professions_.save();
    out["social"]=social_.save();
    out["vehicles"]=vehicles_.save();
    out["diplomacy"]=diplomacy_.save();
    out["exploration"]=exploration_.save();
    out["payments"]=payments_.save();
    out["property"]=property_.save();
    out["quests"]=quests_.save();
    out["space_travel"]=space_travel_.save();
    out["terraforming"]=terraforming_.save();
    return out;
}

// 仅在未发布的候选宿主上恢复，跨域引用必须等目录和驻留关系重建完成再检查。
bool WorldServices::restore(const YAML::Node& snapshot){
    if(!snapshot.IsMap()||snapshot.size()!=10)return false;
    if(!professions_.restore(snapshot["professions"])||!professions_.valid_for(host_.directory_))return false;
    if(!social_.restore(snapshot["social"])||!social_.valid_for(host_.directory_))return false;
    if(!vehicles_.restore(snapshot["vehicles"]))return false;
    if(!diplomacy_.restore(snapshot["diplomacy"]))return false;
    if(!exploration_.restore(snapshot["exploration"]))return false;
    if(!payments_.restore(snapshot["payments"]))return false;
    if(!property_.restore(snapshot["property"]))return false;
    if(!quests_.restore(snapshot["quests"]))return false;
    if(!space_travel_.restore(snapshot["space_travel"]))return false;
    if(!terraforming_.restore(snapshot["terraforming"]))return false;
    const auto character=[&](uint64_t id){return host_.directory_.characters().contains(id);};
    const auto planet=[&](uint64_t id){return host_.directory_.planets().contains(id);};
    if(!quests_.valid_for(character,exploration_,[&](const auto& id){return host_.detached_.valid_item(id);})||
       !space_travel_.valid_for(host_.directory_,vehicles_)||!terraforming_.valid_for(host_.directory_))return false;
    host_.scenes_.for_each_active([&](uint64_t id){
        if(host_.runtime(id).kind()==SceneKind::surface)restore_ground(host_.surface_scene(id));
    });
    if(!property_.valid_for(host_.directory_)||!payments_.valid_for(character)||
       !exploration_.valid_for(character,planet))return false;
    if(!diplomacy_.advance(host_.tick_)||!diplomacy_.valid_for(host_.directory_,host_.organizations()))return false;
    return vehicles_.valid_for([&](auto address){return host_.directory_.valid_address(address);},
        [&](auto id,auto address){
            const auto at=host_.character_location(id);
            return at&&at->address==address;
        });
}
}
