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
    out["construction"]=construction_.save();
    out["dungeons"]=dungeons_.save();
    out["law_enforcement"]=law_enforcement_.save();
    out["population"]=population_.save();
    out["supply_networks"]=supply_networks_.save();
    out["world_events"]=world_events_.save();
    out["commerce"]=commerce_.save();
    out["research"]=research_.save();
    return out;
}

// 仅在未发布的候选宿主上恢复，跨域引用必须等目录和驻留关系重建完成再检查。
bool WorldServices::restore(const YAML::Node& snapshot){
    if(!snapshot.IsMap()||snapshot.size()!=18)return false;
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
    if(!construction_.restore(snapshot["construction"]))return false;
    if(!dungeons_.restore(snapshot["dungeons"]))return false;
    if(!law_enforcement_.restore(snapshot["law_enforcement"]))return false;
    if(!population_.restore(snapshot["population"]))return false;
    if(!supply_networks_.restore(snapshot["supply_networks"]))return false;
    if(!world_events_.restore(snapshot["world_events"]))return false;
    if(!commerce_.restore(snapshot["commerce"]))return false;
    if(!research_.restore(snapshot["research"]))return false;
    const auto character=[&](uint64_t id){return host_.directory_.characters().contains(id);};
    const auto planet=[&](uint64_t id){return host_.directory_.planets().contains(id);};
    const auto player=[&](uint64_t id){return host_.directory_.players().contains(id);};
    const auto dungeon=[&](InstanceAddress at){
        return host_.directory_.valid_address(at)&&host_.directory_.kind(at.instance_id)==SceneKind::dungeon;
    };
    const auto catalog=load_industry_config(host_.root_).construction;
    if(!research_.valid_for(exploration_,character)||
       !commerce_.valid_for(payments_,[&](const auto& item){return host_.detached_.tradable_stack(item);}))return false;
    if(!world_events_.advance(host_.tick_)||!world_events_.valid_for(host_.directory_)||
       !supply_networks_.valid_for(construction_)||!population_.valid_for(construction_,catalog,planet))return false;
    if(!law_enforcement_.advance(host_.tick_)||!law_enforcement_.valid_for(host_.directory_)||
       !dungeons_.valid_for(player,dungeon)||
       !construction_.valid_for(player,terraforming_,catalog))return false;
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
