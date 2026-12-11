#pragma once
#include "nautilus/universe_types.hpp"
#include <map>
#include <optional>
#include <stdexcept>
namespace nautilus {
struct SceneAddress {
    uint64_t universe_id=0,scene_id=0;
    bool operator==(const SceneAddress&)const=default;
};
// 独立领域记录：对象身份及内在数据不保存所属对象的地址或指针。
struct UniverseRecord {uint64_t id=0,seed=0;};
struct PlanetRecord {uint64_t id=0;uint32_t seed=0,style=NAUTILUS_FOREST;bool public_access=false,abandoned=false;};
enum class SceneKind:uint32_t {surface=0,space=1,interior=2};
enum class SceneActivity:uint32_t {on_demand=0,always=1};
struct SceneRecord {
    uint64_t id=0;
    SceneKind kind=SceneKind::surface;
    SceneActivity activity=SceneActivity::on_demand;
    PlanetGeneration generation;
    std::optional<PlanetProgress> progress;
};
struct PlayerRecord {uint64_t id=0;std::string login_key;};
struct CharacterRecord {uint64_t id=0;};
// 归属、位置、挂载及角色拥有权都是可缺省关系，不决定实体是否存在。
struct PlanetPlacement {uint64_t universe_id=0;int64_t x=0,y=0,z=0;};
struct SceneMount {uint64_t universe_id=0,planet_id=0;};
struct CharacterLocation {SceneAddress address;ScenePose placement;};
class WorldDirectory {
public:
    bool add(UniverseRecord v){return valid(v.id)&&universes_.emplace(v.id,v).second;}
    bool add(PlanetRecord v){return valid(v.id)&&v.style>=NAUTILUS_FOREST&&v.style<=NAUTILUS_SNOW&&planets_.emplace(v.id,v).second;}
    bool add(SceneRecord v){return valid(v.id)&&v.kind<=SceneKind::interior&&v.activity<=SceneActivity::always&&scenes_.emplace(v.id,std::move(v)).second;}
    bool add(PlayerRecord v){
        if(!valid(v.id))return false;
        if(!v.login_key.empty())for(const auto& [id,p]:players_)if(p.login_key==v.login_key)return false;
        return players_.emplace(v.id,std::move(v)).second;
    }
    bool add(CharacterRecord v){return valid(v.id)&&characters_.emplace(v.id,v).second;}
    bool place_planet(uint64_t id,PlanetPlacement at){
        if(!planets_.contains(id)||!universes_.contains(at.universe_id))return false;
        for(const auto& [other,m]:mounts_)if(m.planet_id==id&&m.universe_id!=at.universe_id)return false;
        placements_.insert_or_assign(id,at);return true;
    }
    bool unplace_planet(uint64_t id){
        for(const auto& [scene,m]:mounts_)if(m.planet_id==id)return false;
        return placements_.erase(id)!=0;
    }
    bool mount(uint64_t id,SceneMount to){
        const auto s=scenes_.find(id);
        if(s==scenes_.end()||!universes_.contains(to.universe_id))return false;
        if(to.planet_id){
            const auto p=placements_.find(to.planet_id);
            if(p==placements_.end()||p->second.universe_id!=to.universe_id)return false;
        }else if(s->second.kind==SceneKind::surface)return false;
        return mounts_.emplace(id,to).second;
    }
    bool unmount(uint64_t id){return mounts_.erase(id)!=0;}
    bool own_planet(uint64_t planet,uint64_t player){
        const auto it=planets_.find(planet);
        if(it==planets_.end()||it->second.public_access||!players_.contains(player)||owners_.contains(planet))return false;
        owners_.emplace(planet,player);it->second.abandoned=false;return true;
    }
    bool release_planet(uint64_t planet){
        const auto it=owners_.find(planet);if(it==owners_.end())return false;
        if(home(it->second)==planet)homes_.erase(it->second);
        owners_.erase(it);planets_.at(planet).abandoned=true;return true;
    }
    bool assign_character_owner(uint64_t character,uint64_t player){
        if(!characters_.contains(character)||!players_.contains(player))return false;
        return character_owners_.emplace(character,player).second;
    }
    bool unassign_character_owner(uint64_t character){return character_owners_.erase(character)!=0;}
    bool set_spawn(uint64_t universe,uint64_t scene){
        const auto m=mounts_.find(scene);
        if(m==mounts_.end()||m->second.universe_id!=universe||scenes_.at(scene).kind!=SceneKind::surface)return false;
        spawns_.insert_or_assign(universe,scene);return true;
    }
    void clear_spawn(uint64_t universe){spawns_.erase(universe);}
    bool remove_universe(uint64_t id){
        for(const auto& [p,v]:placements_)if(v.universe_id==id)return false;
        for(const auto& [s,v]:mounts_)if(v.universe_id==id)return false;
        if(spawns_.contains(id))return false;
        return universes_.erase(id)!=0;
    }
    bool remove_planet(uint64_t id){return !placements_.contains(id)&&!owners_.contains(id)&&planets_.erase(id)!=0;}
    bool remove_scene(uint64_t id){
        for(const auto& [u,s]:spawns_)if(s==id)return false;
        return !mounts_.contains(id)&&scenes_.erase(id)!=0;
    }
    bool remove_player(uint64_t id){
        for(const auto& [p,v]:owners_)if(v==id)return false;
        for(const auto& [c,v]:character_owners_)if(v==id)return false;
        return players_.erase(id)!=0;
    }
    bool remove_character(uint64_t id){return !character_owners_.contains(id)&&characters_.erase(id)!=0;}
    uint64_t owner(uint64_t planet)const noexcept{const auto it=owners_.find(planet);return it==owners_.end()?0:it->second;}
    uint64_t home(uint64_t player)const noexcept{
        const auto it=homes_.find(player);return it==homes_.end()?0:it->second;
    }
    size_t owned_count(uint64_t player)const noexcept{
        size_t count=0;for(const auto& [id,owner]:owners_)if(owner==player)++count;return count;
    }
    bool set_home(uint64_t player,uint64_t planet){
        if(!player||owner(planet)!=player)return false;
        homes_.insert_or_assign(player,planet);return true;
    }
    void clear_home(uint64_t player){homes_.erase(player);}
    bool transfer_planet(uint64_t planet,uint64_t from,uint64_t to){
        const auto it=owners_.find(planet);
        if(it==owners_.end()||it->second!=from||!players_.contains(to)||from==to)return false;
        if(home(from)==planet)homes_.erase(from);
        it->second=to;return true;
    }
    uint64_t character_owner(uint64_t character)const noexcept{const auto it=character_owners_.find(character);return it==character_owners_.end()?0:it->second;}
    uint64_t player_for(std::string_view login)const noexcept{for(const auto& [id,p]:players_)if(p.login_key==login)return id;return 0;}
    uint64_t landing_scene(uint64_t universe,uint64_t planet)const noexcept{
        for(const auto& [id,m]:mounts_)if(m.universe_id==universe&&m.planet_id==planet&&scenes_.at(id).kind==SceneKind::surface)return id;
        return 0;
    }
    uint64_t spawn(uint64_t universe)const noexcept{const auto it=spawns_.find(universe);return it==spawns_.end()?0:it->second;}
    bool valid_address(SceneAddress a)const noexcept{const auto it=mounts_.find(a.scene_id);return it!=mounts_.end()&&it->second.universe_id==a.universe_id;}
    const auto& universes()const noexcept{return universes_;}
    const auto& planets()const noexcept{return planets_;}
    const auto& scenes()const noexcept{return scenes_;}
    const auto& players()const noexcept{return players_;}
    const auto& characters()const noexcept{return characters_;}
    const auto& placements()const noexcept{return placements_;}
    const auto& mounts()const noexcept{return mounts_;}
    const auto& owners()const noexcept{return owners_;}
    const auto& homes()const noexcept{return homes_;}
    const auto& character_owners()const noexcept{return character_owners_;}
    const auto& spawns()const noexcept{return spawns_;}
    void set_activity(uint64_t id,SceneActivity activity){scenes_.at(id).activity=activity;}
    void save_scene(uint64_t id,PlanetProgress progress){scenes_.at(id).progress=std::move(progress);}
    void activate_scene(uint64_t id,PlanetGeneration generation){auto& s=scenes_.at(id);s.generation=std::move(generation);s.progress.reset();}
private:
    static bool valid(uint64_t id)noexcept{return id&&id<=9007199254740991ULL;}
    std::map<uint64_t,UniverseRecord> universes_;
    std::map<uint64_t,PlanetRecord> planets_;
    std::map<uint64_t,SceneRecord> scenes_;
    std::map<uint64_t,PlayerRecord> players_;
    std::map<uint64_t,CharacterRecord> characters_;
    std::map<uint64_t,PlanetPlacement> placements_;
    std::map<uint64_t,SceneMount> mounts_;
    std::map<uint64_t,uint64_t> owners_,homes_,character_owners_,spawns_;
};
}
