#pragma once

#include "gamekit/territory/territory.hpp"
#include "nautilus/scene_types.hpp"
#include <functional>
#include <map>
#include <optional>
#include <string_view>

namespace nautilus {

struct PlanetPlacement {
    uint64_t universe_id=0;
    int64_t x=0,y=0,z=0;
    bool operator==(const PlanetPlacement&)const=default;
};

namespace business::simulation::world_directory {

// 每个宇宙只有一个星系。中心被动黑洞与星球的位置使用同一套星图坐标。
struct GalaxyRecord {
    uint64_t id=0,black_hole_id=0;
    int64_t x=0,y=0,z=0;
    bool operator==(const GalaxyRecord&)const=default;
};

// 按值返回。按星球查询时不选分线，纯空间实例没有所属星球和星球坐标。
struct WorldEntry {
    uint64_t universe_id=0;
    GalaxyRecord galaxy;
    uint64_t planet_id=0,instance_id=0,owner_id=0,revision=0;
    bool public_access=false,abandoned=false;
    uint32_t planet_type_id=0,seed=0;
    std::optional<PlanetPlacement> placement;
    bool operator==(const WorldEntry&)const=default;
};

} // namespace business::simulation::world_directory

// 不同种类的编号相互独立。新宇宙以自身编号确定初始星系和中心黑洞的稳定编号。
struct UniverseRecord {
    uint64_t id=0,seed=0;
    business::simulation::world_directory::GalaxyRecord galaxy{id,id};
};
struct PlanetRecord {uint64_t id=0;uint32_t seed=0,planet_type_id=0;bool public_access=false,abandoned=false;};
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
struct InstanceMount {uint64_t universe_id=0,planet_id=0;};
struct CharacterLocation {InstanceAddress address;ScenePlacement placement;};

class WorldDirectory {
public:
    // 目录版本覆盖星图、产权、场景定义和挂载。模拟进度及玩家在线状态不使星图失效。
    uint64_t revision()const noexcept{return revision_;}
    bool restore_revision(uint64_t saved)noexcept;
    std::optional<business::simulation::world_directory::WorldEntry>
        lookup_destination(uint64_t universe,uint64_t planet,uint64_t instance)const noexcept;

    bool add(UniverseRecord v);
    bool add(PlanetRecord v);
    bool add(SceneDefinition v);
    bool add(InstanceRecord v);
    bool add(PlayerRecord v);
    bool add(CharacterRecord v);
    bool remove_universe(uint64_t id);
    bool remove_planet(uint64_t id);
    bool remove_definition(uint64_t id);
    bool remove_instance(uint64_t id);
    bool remove_player(uint64_t id);
    bool remove_character(uint64_t id);

    bool place_planet(uint64_t id,PlanetPlacement at);
    bool unplace_planet(uint64_t id);
    // 宿主可用候选挂载验证和激活实例，回调内不得再次修改目录结构。
    bool mount(uint64_t id,InstanceMount to,const std::function<bool()>& prepare={});
    bool unmount(uint64_t id);
    bool set_spawn(uint64_t universe,uint64_t scene);
    void clear_spawn(uint64_t universe);
    uint64_t spawn(uint64_t universe)const noexcept;
    SceneKind kind(uint64_t instance)const;
    bool has_surface(uint64_t universe,uint64_t planet)const noexcept;
    bool selectable(InstanceAddress address)const;
    bool valid_address(InstanceAddress address)const noexcept{return find_mount(address)!=nullptr;}
    void set_activity(uint64_t id,InstanceActivity activity);
    void set_instance_data(uint64_t id,InstanceData data);

    bool own_planet(uint64_t planet,uint64_t player);
    bool release_planet(uint64_t planet);
    bool transfer_planet(uint64_t planet,uint64_t from,uint64_t to);
    uint64_t owner(uint64_t planet)const noexcept{return territories_.owner(planet);}
    size_t owned_count(uint64_t player)const noexcept{return territories_.owned_count(player);}
    bool set_home(uint64_t player,uint64_t planet);
    void clear_home(uint64_t player){homes_.erase(player);}
    uint64_t home(uint64_t player)const noexcept;
    bool assign_character_owner(uint64_t character,uint64_t player);
    bool unassign_character_owner(uint64_t character){return character_owners_.erase(character)!=0;}
    uint64_t character_owner(uint64_t character)const noexcept;
    uint64_t player_for(std::string_view login)const noexcept;

    const auto& universes()const noexcept{return universes_;}
    const auto& planets()const noexcept{return planets_;}
    const auto& definitions()const noexcept{return definitions_;}
    const auto& instances()const noexcept{return instances_;}
    const auto& players()const noexcept{return players_;}
    const auto& characters()const noexcept{return characters_;}
    const auto& placements()const noexcept{return placements_;}
    const auto& mounts()const noexcept{return mounts_;}
    auto owners()const{return territories_.capture().owners;}
    const auto& homes()const noexcept{return homes_;}
    const auto& character_owners()const noexcept{return character_owners_;}
    const auto& spawns()const noexcept{return spawns_;}

private:
    bool can_update()const noexcept{return revision_<UINT64_MAX-1;}
    const InstanceMount* find_mount(InstanceAddress address)const noexcept;
    uint64_t revision_=0;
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

} // namespace nautilus
