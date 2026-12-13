#pragma once
#include "gamekit/territory/territory.hpp"
#include "nautilus/scene_types.hpp"
#include <map>
#include <optional>
#include <stdexcept>
namespace nautilus {
// 独立领域记录：对象身份及内在数据不保存所属对象的地址或指针。
struct UniverseRecord {uint64_t id=0,seed=0;};
struct PlanetRecord {uint64_t id=0;uint32_t seed=0,style=NAUTILUS_FOREST;bool public_access=false,abandoned=false;};
// 模板身份与运行状态分离。模板不可原地改类型，实例可独立休眠和恢复。
struct SceneDefinition {
    uint64_t id;
    SceneKind kind=SceneKind::surface;
    bool allow_multiple=false;
};
struct InstanceRecord {
    uint64_t id,scene_id;
    InstanceData data;
    InstanceActivity activity=InstanceActivity::on_demand;
};
struct PlayerRecord {uint64_t id=0;std::string login_key;};
struct CharacterRecord {uint64_t id=0;EntityId entity_id=0;};
// 归属、位置、挂载及角色拥有权都是可缺省关系，不决定实体是否存在。
struct PlanetPlacement {uint64_t universe_id=0;int64_t x=0,y=0,z=0;};
struct InstanceMount {uint64_t universe_id=0,planet_id=0;};
struct CharacterLocation {InstanceAddress address;ScenePlacement placement;};
class WorldDirectory {
public:
    bool add(UniverseRecord v){return valid(v.id)&&universes_.emplace(v.id,v).second;}
    bool add(PlanetRecord v){return valid(v.id)&&v.style>=NAUTILUS_FOREST&&v.style<=NAUTILUS_SNOW&&planets_.emplace(v.id,v).second;}
    bool add(SceneDefinition v){
        return valid(v.id)&&v.kind<=SceneKind::dungeon&&definitions_.emplace(v.id,v).second;
    }
    bool remove_definition(uint64_t id){
        for(const auto& [key,instance]:instances_)if(instance.scene_id==id)return false;
        return definitions_.erase(id)!=0;
    }
    const auto& definitions()const noexcept{return definitions_;}
    SceneKind kind(uint64_t instance)const{return definitions_.at(instances_.at(instance).scene_id).kind;}
    bool add(InstanceRecord v){
        const auto definition=definitions_.find(v.scene_id);
        if(!valid(v.id)||definition==definitions_.end()||v.activity>InstanceActivity::always||
           !valid_instance_data(definition->second.kind,v.data))return false;
        if(!definition->second.allow_multiple)
            for(const auto& [key,other]:instances_)if(other.scene_id==v.scene_id)return false;
        return instances_.emplace(v.id,std::move(v)).second;
    }
    bool add(PlayerRecord v){
        if(!valid(v.id))return false;
        if(!v.login_key.empty())for(const auto& [id,p]:players_)if(p.login_key==v.login_key)return false;
        return players_.emplace(v.id,std::move(v)).second;
    }
    bool add(CharacterRecord v){return valid(v.id)&&valid(v.entity_id)&&characters_.emplace(v.id,v).second;}
    bool place_planet(uint64_t id,PlanetPlacement at){
        if(!planets_.contains(id)||!universes_.contains(at.universe_id))return false;
        for(const auto& [other,m]:mounts_)if(m.planet_id==id&&m.universe_id!=at.universe_id)return false;
        placements_.insert_or_assign(id,at);return true;
    }
    bool unplace_planet(uint64_t id){
        for(const auto& [scene,m]:mounts_)if(m.planet_id==id)return false;
        return placements_.erase(id)!=0;
    }
    bool mount(uint64_t id,InstanceMount to){
        const auto s=instances_.find(id);
        if(s==instances_.end()||!universes_.contains(to.universe_id))return false;
        if(to.planet_id){
            const auto p=placements_.find(to.planet_id);
            if(p==placements_.end()||p->second.universe_id!=to.universe_id)return false;
            // 可认领星球只保留一个持久地表，公共星球才可开分线。
            if(kind(id)==SceneKind::surface&&!planets_.at(to.planet_id).public_access&&has_surface(to.universe_id,to.planet_id))return false;
        }else if(kind(id)==SceneKind::surface)return false;
        return mounts_.emplace(id,to).second;
    }
    bool unmount(uint64_t id){
        const auto mount=mounts_.find(id);
        if(mount==mounts_.end())return false;
        // 出生点依赖当前挂载，不能随实例编号迁往另一个宇宙。
        const auto universe=mount->second.universe_id;
        if(spawn(universe)==id)clear_spawn(universe);
        mounts_.erase(mount);
        return true;
    }
    bool own_planet(uint64_t planet,uint64_t player){
        const auto it=planets_.find(planet);
        if(it==planets_.end()||it->second.public_access||!players_.contains(player))return false;
        if(!territories_.claim(planet,player))return false;
        it->second.abandoned=false;return true;
    }
    bool release_planet(uint64_t planet){
        const auto player=owner(planet);
        if(!territories_.release(planet,player))return false;
        if(home(player)==planet)homes_.erase(player);
        planets_.at(planet).abandoned=true;return true;
    }
    bool assign_character_owner(uint64_t character,uint64_t player){
        if(!characters_.contains(character)||!players_.contains(player))return false;
        return character_owners_.emplace(character,player).second;
    }
    bool unassign_character_owner(uint64_t character){return character_owners_.erase(character)!=0;}
    bool set_spawn(uint64_t universe,uint64_t scene){
        if(!valid_address({universe,scene}))return false;
        spawns_.insert_or_assign(universe,scene);return true;
    }
    void clear_spawn(uint64_t universe){spawns_.erase(universe);}
    bool remove_universe(uint64_t id){
        for(const auto& [p,v]:placements_)if(v.universe_id==id)return false;
        for(const auto& [s,v]:mounts_)if(v.universe_id==id)return false;
        if(spawns_.contains(id))return false;
        return universes_.erase(id)!=0;
    }
    bool remove_planet(uint64_t id){return !placements_.contains(id)&&!owner(id)&&planets_.erase(id)!=0;}
    bool remove_instance(uint64_t id){
        for(const auto& [u,s]:spawns_)if(s==id)return false;
        return !mounts_.contains(id)&&instances_.erase(id)!=0;
    }
    bool remove_player(uint64_t id){
        if(owned_count(id))return false;
        for(const auto& [c,v]:character_owners_)if(v==id)return false;
        return players_.erase(id)!=0;
    }
    bool remove_character(uint64_t id){return !character_owners_.contains(id)&&characters_.erase(id)!=0;}
    uint64_t owner(uint64_t planet)const noexcept{return territories_.owner(planet);}
    uint64_t home(uint64_t player)const noexcept{
        const auto it=homes_.find(player);return it==homes_.end()?0:it->second;
    }
    size_t owned_count(uint64_t player)const noexcept{return territories_.owned_count(player);}
    bool set_home(uint64_t player,uint64_t planet){
        if(!player||owner(planet)!=player)return false;
        homes_.insert_or_assign(player,planet);return true;
    }
    void clear_home(uint64_t player){homes_.erase(player);}
    bool transfer_planet(uint64_t planet,uint64_t from,uint64_t to){
        if(!players_.contains(to)||!territories_.transfer(planet,from,to))return false;
        if(home(from)==planet)homes_.erase(from);
        return true;
    }
    uint64_t character_owner(uint64_t character)const noexcept{const auto it=character_owners_.find(character);return it==character_owners_.end()?0:it->second;}
    uint64_t player_for(std::string_view login)const noexcept{for(const auto& [id,p]:players_)if(p.login_key==login)return id;return 0;}
    bool has_surface(uint64_t universe,uint64_t planet)const noexcept{
        for(const auto& [id,m]:mounts_)if(m.universe_id==universe&&m.planet_id==planet&&kind(id)==SceneKind::surface)return true;
        return false;
    }
    // 星图只开放公共分线和公共空间。私人地表统一通过星球入口访问。
    bool selectable(InstanceAddress address)const{
        const auto* mount=find_mount(address);
        return mount&&(!mount->planet_id||planets_.at(mount->planet_id).public_access);
    }
    uint64_t spawn(uint64_t universe)const noexcept{const auto it=spawns_.find(universe);return it==spawns_.end()?0:it->second;}
    bool valid_address(InstanceAddress address)const noexcept{return find_mount(address)!=nullptr;}
    const auto& universes()const noexcept{return universes_;}
    const auto& planets()const noexcept{return planets_;}
    const auto& instances()const noexcept{return instances_;}
    const auto& players()const noexcept{return players_;}
    const auto& characters()const noexcept{return characters_;}
    const auto& placements()const noexcept{return placements_;}
    const auto& mounts()const noexcept{return mounts_;}
    auto owners()const{return territories_.capture().owners;}
    const auto& homes()const noexcept{return homes_;}
    const auto& character_owners()const noexcept{return character_owners_;}
    const auto& spawns()const noexcept{return spawns_;}
    void set_activity(uint64_t id,InstanceActivity activity){instances_.at(id).activity=activity;}
    void set_instance_data(uint64_t id,InstanceData data){
        auto& record=instances_.at(id);
        if(!valid_instance_data(kind(id),data))throw std::logic_error("场景数据与类型不一致");
        record.data=std::move(data);
    }
private:
    const InstanceMount* find_mount(InstanceAddress address)const noexcept{
        const auto it=mounts_.find(address.instance_id);
        if(it==mounts_.end()||it->second.universe_id!=address.universe_id)return nullptr;
        return &it->second;
    }
    static bool valid(uint64_t id)noexcept{return id&&id<=9007199254740991ULL;}
    std::map<uint64_t,UniverseRecord> universes_;
    std::map<uint64_t,PlanetRecord> planets_;
    std::map<uint64_t,SceneDefinition> definitions_;
    std::map<uint64_t,InstanceRecord> instances_;
    std::map<uint64_t,PlayerRecord> players_;
    std::map<uint64_t,CharacterRecord> characters_;
    std::map<uint64_t,PlanetPlacement> placements_;
    std::map<uint64_t,InstanceMount> mounts_;
    gamekit::territory::TerritoryManager territories_;
    std::map<uint64_t,uint64_t> homes_,character_owners_,spawns_;
};
}
