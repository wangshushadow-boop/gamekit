#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
YAML::Node WorldServices::save()const{
    YAML::Node out;
    out["professions"]=professions_.save();
    out["social"]=social_.save();
    return out;
}

// 仅在未发布的候选宿主上恢复，跨域引用必须等目录和驻留关系重建完成再检查。
bool WorldServices::restore(const YAML::Node& snapshot){
    if(!snapshot.IsMap()||snapshot.size()!=2)return false;
    if(!professions_.restore(snapshot["professions"])||!professions_.valid_for(host_.directory_))return false;
    if(!social_.restore(snapshot["social"])||!social_.valid_for(host_.directory_))return false;
    return true;
}
}
