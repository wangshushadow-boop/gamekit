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
    return out;
}

// 仅在未发布的候选宿主上恢复，跨域引用必须等目录和驻留关系重建完成再检查。
bool WorldServices::restore(const YAML::Node& snapshot){
    if(!snapshot.IsMap()||snapshot.size()!=7)return false;
    if(!professions_.restore(snapshot["professions"])||!professions_.valid_for(host_.directory_))return false;
    if(!social_.restore(snapshot["social"])||!social_.valid_for(host_.directory_))return false;
    if(!vehicles_.restore(snapshot["vehicles"]))return false;
    if(!diplomacy_.restore(snapshot["diplomacy"]))return false;
    if(!exploration_.restore(snapshot["exploration"]))return false;
    if(!payments_.restore(snapshot["payments"]))return false;
    if(!property_.restore(snapshot["property"]))return false;
    const auto character=[&](uint64_t id){return host_.directory_.characters().contains(id);};
    const auto planet=[&](uint64_t id){return host_.directory_.planets().contains(id);};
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
