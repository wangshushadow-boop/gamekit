#include "nautilus/business/simulation/world_directory.hpp"
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {

bool valid(uint64_t id)noexcept{return id&&id<=9007199254740991ULL;}

uint64_t related(const std::map<uint64_t,uint64_t>& records,uint64_t id)noexcept{
    const auto it=records.find(id);
    return it==records.end()?0:it->second;
}

} // namespace

bool WorldDirectory::restore_revision(uint64_t saved)noexcept{
    // 候选目录重建现存记录产生最低版本。删除、迁移和易主会使存档版本更高。
    if(saved<revision_||saved==UINT64_MAX)return false;
    revision_=saved;
    return true;
}

std::optional<business::simulation::world_directory::WorldEntry>
WorldDirectory::lookup_destination(uint64_t universe,uint64_t planet,uint64_t instance)const noexcept{
    if(bool(planet)==bool(instance))return {};
    const auto world=universes_.find(universe);
    if(world==universes_.end())return {};
    if(instance){
        const auto* mount=find_mount({universe,instance});
        if(!mount)return {};
        planet=mount->planet_id;
    }
    business::simulation::world_directory::WorldEntry entry;
    entry.universe_id=universe;
    entry.galaxy=world->second.galaxy;
    entry.instance_id=instance;
    entry.revision=revision_;
    if(!planet){
        entry.public_access=true;
        return entry;
    }
    const auto placement=placements_.find(planet);
    if(placement==placements_.end()||placement->second.universe_id!=universe)return {};
    const auto& body=planets_.at(planet);
    entry.planet_id=planet;
    entry.placement=placement->second;
    entry.planet_type_id=body.planet_type_id;
    entry.seed=body.seed;
    entry.public_access=body.public_access;
    entry.abandoned=body.abandoned;
    entry.owner_id=owner(planet);
    return entry;
}

bool WorldDirectory::add(UniverseRecord v){
    if(!can_update()||!valid(v.id)||!valid(v.galaxy.id)||!valid(v.galaxy.black_hole_id))return false;
    for(const auto& [id,world]:universes_)
        if(world.galaxy.id==v.galaxy.id||world.galaxy.black_hole_id==v.galaxy.black_hole_id)return false;
    if(!universes_.emplace(v.id,v).second)return false;
    ++revision_;
    return true;
}

bool WorldDirectory::add(PlanetRecord v){
    if(!can_update()||!valid(v.id)||!v.planet_type_id||(v.public_access&&v.abandoned))return false;
    if(!planets_.emplace(v.id,v).second)return false;
    ++revision_;
    return true;
}

bool WorldDirectory::add(SceneDefinition v){
    if(!can_update()||!valid(v.id)||v.kind>SceneKind::dungeon||!definitions_.emplace(v.id,v).second)return false;
    ++revision_;
    return true;
}

bool WorldDirectory::add(InstanceRecord v){
    const auto definition=definitions_.find(v.scene_id);
    if(!can_update()||!valid(v.id)||definition==definitions_.end()||v.activity>InstanceActivity::always||
       !valid_instance_data(definition->second.kind,v.data))return false;
    if(!definition->second.allow_multiple)
        for(const auto& [id,other]:instances_)if(other.scene_id==v.scene_id)return false;
    if(!instances_.emplace(v.id,std::move(v)).second)return false;
    ++revision_;
    return true;
}

bool WorldDirectory::add(PlayerRecord v){
    if(!valid(v.id))return false;
    if(!v.login_key.empty()&&player_for(v.login_key))return false;
    return players_.emplace(v.id,std::move(v)).second;
}

bool WorldDirectory::add(CharacterRecord v){
    return valid(v.id)&&valid(v.entity_id)&&characters_.emplace(v.id,v).second;
}

bool WorldDirectory::remove_universe(uint64_t id){
    for(const auto& [planet,p]:placements_)if(p.universe_id==id)return false;
    for(const auto& [scene,m]:mounts_)if(m.universe_id==id)return false;
    if(!can_update()||!universes_.erase(id))return false;
    ++revision_;
    return true;
}

bool WorldDirectory::remove_planet(uint64_t id){
    if(!can_update()||placements_.contains(id)||owner(id)||!planets_.erase(id))return false;
    ++revision_;
    return true;
}

bool WorldDirectory::remove_definition(uint64_t id){
    for(const auto& [key,instance]:instances_)if(instance.scene_id==id)return false;
    if(!can_update()||!definitions_.erase(id))return false;
    ++revision_;
    return true;
}

bool WorldDirectory::remove_instance(uint64_t id){
    if(!can_update()||mounts_.contains(id)||!instances_.erase(id))return false;
    ++revision_;
    return true;
}

bool WorldDirectory::remove_player(uint64_t id){
    if(owned_count(id))return false;
    for(const auto& [character,player]:character_owners_)if(player==id)return false;
    return players_.erase(id)!=0;
}

bool WorldDirectory::remove_character(uint64_t id){
    return !character_owners_.contains(id)&&characters_.erase(id)!=0;
}

bool WorldDirectory::place_planet(uint64_t id,PlanetPlacement at){
    if(!planets_.contains(id)||!universes_.contains(at.universe_id))return false;
    const auto old=placements_.find(id);
    if(old!=placements_.end()&&old->second==at)return true;
    if(!can_update())return false;
    if(old!=placements_.end()&&old->second.universe_id!=at.universe_id)
        for(const auto& [scene,m]:mounts_)if(m.planet_id==id)return false;
    placements_.insert_or_assign(id,at);
    ++revision_;
    return true;
}

bool WorldDirectory::unplace_planet(uint64_t id){
    for(const auto& [scene,m]:mounts_)if(m.planet_id==id)return false;
    if(!can_update()||!placements_.erase(id))return false;
    ++revision_;
    return true;
}

bool WorldDirectory::mount(uint64_t id,InstanceMount to,const std::function<bool()>& prepare){
    if(!can_update()||!instances_.contains(id)||!universes_.contains(to.universe_id)||mounts_.contains(id))return false;
    if(to.planet_id){
        const auto p=placements_.find(to.planet_id);
        if(p==placements_.end()||p->second.universe_id!=to.universe_id)return false;
        // 可认领星球只保留一个持久地表，公共星球才可开分线。
        if(kind(id)==SceneKind::surface&&!planets_.at(to.planet_id).public_access&&has_surface(to.universe_id,to.planet_id))return false;
    }else if(kind(id)==SceneKind::surface)return false;
    const auto candidate=mounts_.emplace(id,to).first;
    try{
        if(prepare&&!prepare()){
            mounts_.erase(candidate);
            return false;
        }
    }catch(...){
        mounts_.erase(candidate);
        throw;
    }
    ++revision_;
    return true;
}

bool WorldDirectory::unmount(uint64_t id){
    const auto mount=mounts_.find(id);
    if(!can_update()||mount==mounts_.end())return false;
    // 出生点依赖当前挂载，不能随实例编号迁往另一个宇宙。
    const auto universe=mount->second.universe_id;
    if(spawn(universe)==id)clear_spawn(universe);
    mounts_.erase(mount);
    ++revision_;
    return true;
}

const InstanceMount* WorldDirectory::find_mount(InstanceAddress address)const noexcept{
    const auto it=mounts_.find(address.instance_id);
    if(it==mounts_.end()||it->second.universe_id!=address.universe_id)return nullptr;
    return &it->second;
}

bool WorldDirectory::set_spawn(uint64_t universe,uint64_t scene){
    if(!valid_address({universe,scene}))return false;
    spawns_.insert_or_assign(universe,scene);
    return true;
}

void WorldDirectory::clear_spawn(uint64_t universe){spawns_.erase(universe);}
uint64_t WorldDirectory::spawn(uint64_t universe)const noexcept{return related(spawns_,universe);}
SceneKind WorldDirectory::kind(uint64_t instance)const{return definitions_.at(instances_.at(instance).scene_id).kind;}

bool WorldDirectory::has_surface(uint64_t universe,uint64_t planet)const noexcept{
    for(const auto& [id,m]:mounts_)
        if(m.universe_id==universe&&m.planet_id==planet&&kind(id)==SceneKind::surface)return true;
    return false;
}

bool WorldDirectory::selectable(InstanceAddress address)const{
    const auto entry=lookup_destination(address.universe_id,0,address.instance_id);
    return entry&&entry->public_access;
}

void WorldDirectory::set_activity(uint64_t id,InstanceActivity activity){
    if(activity>InstanceActivity::always)throw std::logic_error("无效场景活动策略");
    instances_.at(id).activity=activity;
}

void WorldDirectory::set_instance_data(uint64_t id,InstanceData data){
    auto& record=instances_.at(id);
    if(!valid_instance_data(kind(id),data))throw std::logic_error("场景数据与类型不一致");
    record.data=std::move(data);
}

bool WorldDirectory::own_planet(uint64_t planet,uint64_t player){
    const auto it=planets_.find(planet);
    if(!can_update()||it==planets_.end()||it->second.public_access||!players_.contains(player))return false;
    if(!territories_.claim(planet,player))return false;
    it->second.abandoned=false;
    ++revision_;
    return true;
}

bool WorldDirectory::release_planet(uint64_t planet){
    const auto player=owner(planet);
    if(!can_update()||!territories_.release(planet,player))return false;
    if(home(player)==planet)clear_home(player);
    planets_.at(planet).abandoned=true;
    ++revision_;
    return true;
}

bool WorldDirectory::transfer_planet(uint64_t planet,uint64_t from,uint64_t to){
    if(!can_update()||!players_.contains(to)||!territories_.transfer(planet,from,to))return false;
    if(home(from)==planet)clear_home(from);
    ++revision_;
    return true;
}

bool WorldDirectory::set_home(uint64_t player,uint64_t planet){
    if(!player||owner(planet)!=player)return false;
    homes_.insert_or_assign(player,planet);
    return true;
}

uint64_t WorldDirectory::home(uint64_t player)const noexcept{return related(homes_,player);}

bool WorldDirectory::assign_character_owner(uint64_t character,uint64_t player){
    if(!characters_.contains(character)||!players_.contains(player))return false;
    return character_owners_.emplace(character,player).second;
}

uint64_t WorldDirectory::character_owner(uint64_t character)const noexcept{return related(character_owners_,character);}

uint64_t WorldDirectory::player_for(std::string_view login)const noexcept{
    for(const auto& [id,p]:players_)if(p.login_key==login)return id;
    return 0;
}

} // namespace nautilus
