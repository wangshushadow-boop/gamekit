#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <cmath>
#include <unordered_set>
#include <stdexcept>

namespace nautilus {
bool GameHost::create_universe(uint64_t id,uint64_t seed){return directory_.add(UniverseRecord{id,seed});}
bool GameHost::create_planet(PlanetRecord v){return rules_.config().types.contains(v.planet_type_id)&&directory_.add(v);}
bool GameHost::create_instance(uint64_t instance,uint64_t scene_id,const std::optional<SurfaceInstanceData>& initial){
    auto it=directory_.definitions().find(scene_id);
    if(it==directory_.definitions().end()||(initial&&it->second.kind!=SceneKind::surface))return false;
    InstanceRecord v{instance,scene_id,{}};
    if(it->second.kind==SceneKind::surface)v.data=initial.value_or(SurfaceInstanceData{});
    const auto* surface=std::get_if<SurfaceInstanceData>(&v.data);
    if(surface&&surface->progress){
        std::unordered_set<uint64_t> imported;
        for(const auto& facility:surface->progress->facilities)for(const auto& row:facility.items){
            const auto id=row.item_id;
            if(!id||id>=item_ids_->next()||!imported.insert(id).second||
               detached_.contains_item(id)||scenes_.contains_item(id))return false;
        }
    }
    if(directory_.instances().contains(instance))return false;
    try{
        if(surface&&surface->progress&&!entities_->restore_surface(instance,*surface->progress)){
            entities_->destroy_instance(instance);return false;
        }
        if(directory_.add(std::move(v)))return true;
    }catch(...){entities_->destroy_instance(instance);throw;}
    entities_->destroy_instance(instance);return false;
}
bool GameHost::valid_drop(uint64_t instance,const Drop& data)const{
    if(!directory_.instances().contains(instance)||!data.quantity||!detached_.valid_item(data.definition))return false;
    if(directory_.kind(instance)==SceneKind::surface){
        const auto* pose=std::get_if<SurfacePose>(&data.placement);
        return pose&&valid_surface_placement(*pose);
    }
    const auto* pose=std::get_if<CartesianPose>(&data.placement);
    return pose&&pose->valid();
}
EntityId GameHost::spawn_drop(InstanceAddress owner,Drop data){
    if(!directory_.valid_address(owner)||instance_busy(owner.instance_id)||!valid_drop(owner.instance_id,data))return 0;
    const auto id=entities_->create(EntityKind::drop,owner.instance_id);
    try{
        auto it=drops_.emplace(id,std::move(data)).first;
        if(scenes_.active(owner.instance_id))
            runtime(owner.instance_id).cells_.put(id,spatial_position(it->second.placement),Layer::drop);
    }catch(...){drops_.erase(id);entities_->retire(id,{EntityKind::drop,owner.instance_id});throw;}
    return id;
}
const GameHost::Drop* GameHost::drop(EntityId id)const{
    const auto it=drops_.find(id);
    return it==drops_.end()?nullptr:&it->second;
}
bool GameHost::move_drop(EntityId id,InstanceAddress source,InstanceAddress target,ScenePlacement placement){
    auto it=drops_.find(id);
    if(it==drops_.end()||!directory_.valid_address(source)||!directory_.valid_address(target)||
       instance_busy(source.instance_id)||instance_busy(target.instance_id))return false;
    auto& data=it->second;
    if(source==target||entity(id)!=EntityRecord{EntityKind::drop,source.instance_id}||
       !valid_drop(target.instance_id,{data.definition,data.quantity,placement}))return false;
    auto* destination=scenes_.active(target.instance_id)?&runtime(target.instance_id).cells_:nullptr;
    if(destination)destination->put(id,spatial_position(placement),Layer::drop);
    if(!entities_->transfer(id,{EntityKind::drop,source.instance_id},target.instance_id)){
        if(destination)destination->erase(id);
        return false;
    }
    if(scenes_.active(source.instance_id))runtime(source.instance_id).cells_.erase(id);
    data.placement=placement;
    return true;
}
bool GameHost::destroy_drop(EntityId id,InstanceAddress owner){
    if(!directory_.valid_address(owner)||instance_busy(owner.instance_id)||
       !entities_->retire(id,{EntityKind::drop,owner.instance_id}))return false;
    if(scenes_.active(owner.instance_id))runtime(owner.instance_id).cells_.erase(id);
    drops_.erase(id);return true;
}

bool GameHost::place_planet(uint64_t planet,PlanetPlacement at){
    return !services_->planetary_engineering_.references_planet(planet)&&
           rules_.can_place_planet(directory_,planet,at)&&directory_.place_planet(planet,at);
}
bool GameHost::unplace_planet(uint64_t planet){
    return !services_->planetary_engineering_.references_planet(planet)&&
           !services_->law_enforcement_.under_attack(planet)&&!services_->diplomacy_.references_planet(planet)&&
           directory_.unplace_planet(planet);
}
bool GameHost::mount_instance(uint64_t scene,InstanceMount mount){
    return directory_.mount(scene,mount,[&]{
        const InstanceAddress address{mount.universe_id,scene};
        return scenes_.valid_mount(address)&&
            (directory_.instances().at(scene).activity!=InstanceActivity::always||activate_instance(address));
    });
}
bool GameHost::unmount_instance(uint64_t id){
    if(!directory_.mounts().contains(id)||
       services_->city_services_.references_instance(id)||services_->dungeons_.references_instance(id)||
       services_->space_travel_.references({directory_.mounts().at(id).universe_id,id})||
       services_->vehicles_.at({directory_.mounts().at(id).universe_id,id}))return false;
    for(const auto& contest:services_->warfare_.contests())if(contest.target.instance==id)return false;
    if(scenes_.active(id)&&!deactivate_instance(id))return false;
    std::erase_if(locations_,[&](const auto& row){return row.second.address.instance_id==id;});
    return directory_.unmount(id);
}
bool GameHost::destroy_instance(uint64_t id){
    if(directory_.mounts().contains(id)||scenes_.active(id))return false;
    // 资产回执按实例寻址，禁止销毁后重用仍被引用的编号。
    for(const auto& [tx,row]:asset_transactions_)if(row.address.instance_id==id)return false;
    if(!directory_.remove_instance(id))return false;
    std::erase_if(drops_,[&](const auto& row){return entity(row.first)->instance_id==id;});
    entities_->destroy_instance(id);return true;
}

bool GameHost::claim_planet(uint64_t player,uint64_t planet){
    const auto old=rules_.plan_claim(directory_,player,planet);
    if(!old||(*old&&(services_->law_enforcement_.under_attack(*old)||
                     services_->planetary_engineering_.references_planet(*old))))return false;
    if(directory_.owner(planet)==player)return directory_.set_home(player,planet);
    if(!directory_.own_planet(planet,player))return false;
    try{if(!directory_.set_home(player,planet)){directory_.release_planet(planet);return false;}}
    catch(...){directory_.release_planet(planet);throw;}
    if(*old){
        directory_.release_planet(*old);
        services_->property_.forget_planet(*old);
        services_->offline_.forget_planet(*old);
    }
    return true;
}
bool GameHost::abandon_planet(uint64_t player,uint64_t planet){
    if(services_->planetary_engineering_.references_planet(planet)||services_->law_enforcement_.under_attack(planet)||
       !rules_.can_abandon(directory_,player,planet)||!directory_.release_planet(planet))return false;
    services_->offline_.forget_planet(planet);
    services_->property_.forget_planet(planet);
    return true;
}
bool GameHost::transfer_planet(uint64_t planet,uint64_t from,uint64_t to){
    if(services_->planetary_engineering_.references_planet(planet)||services_->law_enforcement_.under_attack(planet)||
       !rules_.can_transfer(directory_,planet,from,to)||!directory_.transfer_planet(planet,from,to))return false;
    services_->offline_.forget_planet(planet);
    services_->property_.forget_planet(planet);
    return true;
}

std::vector<PlanetEntry> GameHost::planets(uint64_t universe)const{
    if(!universe)universe=universe_id();
    std::vector<PlanetEntry> rows;
    for(const auto& [id,at]:directory_.placements())if(at.universe_id==universe){
        const auto& p=directory_.planets().at(id);const auto owner=directory_.owner(id);
        const auto status=p.public_access?NAUTILUS_PUBLIC:owner?NAUTILUS_PRIVATE:p.abandoned?NAUTILUS_ABANDONED:NAUTILUS_UNCLAIMED;
        const auto& type=rules_.config().types.at(p.planet_type_id);
        rows.push_back({{id,owner,at.x,at.y,at.z,type.style,p.seed,static_cast<uint32_t>(status),type.id},directory_.has_surface(universe,id)});
    }
    return rows;
}
nautilus_universe_state GameHost::state()const{
    return {local_?local_->player_id:0,local_?directory_.home(local_->player_id):0,
        local_?directory_.mounts().at(local_->address.instance_id).planet_id:0,tick_,static_cast<uint32_t>(planets().size()),0};
}
bool GameHost::get_weather(uint64_t id,nautilus_weather_state& out)const noexcept{
    const auto it=directory_.planets().find(id);if(it==directory_.planets().end())return false;
    out=scenes_.weather(it->second);return true;
}
}
