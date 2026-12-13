#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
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
    out["production"]=production_.save();
    out["warfare"]=warfare_.save();
    out["city_services"]=city_services_.save();
    out["planetary_engineering"]=planetary_engineering_.save();
    out["offline"]=offline_.save();
    return out;
}

// 仅在未发布的候选宿主上恢复，跨域引用必须等目录和驻留关系重建完成再检查。
bool WorldServices::restore(const YAML::Node& snapshot){
    if(!snapshot.IsMap()||snapshot.size()!=23)return false;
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
    if(!production_.restore(snapshot["production"]))return false;
    if(!warfare_.restore(snapshot["warfare"]))return false;
    if(!city_services_.restore(snapshot["city_services"]))return false;
    if(!planetary_engineering_.restore(snapshot["planetary_engineering"]))return false;
    if(!offline_.restore(snapshot["offline"]))return false;
    const auto character=[&](uint64_t id){return host_.directory_.characters().contains(id);};
    const auto planet=[&](uint64_t id){return host_.directory_.planets().contains(id);};
    const auto player=[&](uint64_t id){return host_.directory_.players().contains(id);};
    const auto dungeon=[&](InstanceAddress at){
        return host_.directory_.valid_address(at)&&host_.directory_.kind(at.instance_id)==SceneKind::dungeon;
    };
    const auto industry=load_industry_config(host_.root_);
    const auto& catalog=industry.construction;
    const auto interior=[&](InstanceAddress at){
        return host_.directory_.valid_address(at)&&host_.directory_.kind(at.instance_id)==SceneKind::interior&&
               !host_.directory_.mounts().at(at.instance_id).planet_id;
    };
    if(!offline_.valid_for(host_.tick_*simulation_step_ms,character,player,planet)||
       !planetary_engineering_.valid_for(host_.directory_,[&](const auto& request){
           const auto site=building(request.engine);
           const auto* def=site?catalog.building(site->kind):nullptr;
           return def&&def->planetary_engine&&valid_engine(request);
       }))return false;
    if(!commerce_.valid_freight(payments_,supply_networks_,social_,
        [&](uint64_t id){return host_.directory_.character_owner(id);}))return false;
    if(!production_.valid_for(construction_,industry,character)||
       !city_services_.valid_for(payments_,character,interior))return false;
    for(const auto& battle:warfare_.contests()){
        const auto& mounts=host_.directory_.mounts();
        const auto at=mounts.find(battle.target.instance);
        if(at==mounts.end()||at->second.planet_id!=battle.target.planet||
           host_.directory_.kind(battle.target.instance)!=SceneKind::surface)return false;
        for(const auto& p:battle.participants){
            if(!player(p.player)||(p.guild&&!host_.organizations().contains(p.guild)))return false;
            if(!battle.control){
                const auto team=membership(p.player);
                if(!team||team->party!=p.party||team->guild!=p.guild)return false;
            }
        }
        if(battle.response_id){
            const auto case_file=law_enforcement_.incident_view(battle.response_id);
            if(!case_file||case_file->planet!=battle.target.planet||case_file->incident!=battle.target.round||
               case_file->owner!=battle.owner||case_file->attacker!=battle.attacker||
               case_file->principal!=battle.principal||
               (case_file->status>=business::community::law_enforcement::Status::closed)!=battle.control.has_value()||
               (!battle.landed&&case_file->status!=business::community::law_enforcement::Status::pending))return false;
        }else if(!host_.directory_.planets().at(battle.target.planet).public_access)return false;
    }
    if(!research_.valid_for(exploration_,character)||
       !commerce_.valid_for(payments_,[&](const auto& item){return host_.detached_.tradable_stack(item);}))return false;
    if(!world_events_.advance(host_.tick_)||!world_events_.valid_for(host_.directory_)||
       !supply_networks_.valid_for(construction_)||!population_.valid_for(construction_,catalog,planet))return false;
    if(!law_enforcement_.advance(host_.tick_)||!law_enforcement_.valid_for(host_.directory_)||
       !dungeons_.valid_for(player,dungeon)||
       !construction_.valid_for(player,terraforming_,catalog))return false;
    if(!quests_.valid_for(character,exploration_,[&](const auto& id){return host_.detached_.valid_item(id);},
                         [&](const auto& id){return host_.detached_.tradable_stack(id);})||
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
