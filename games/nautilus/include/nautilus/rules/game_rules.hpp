#pragma once
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/planet.hpp"
#include <filesystem>
namespace nautilus {
enum class DisconnectPolicy:uint8_t {despawn,keep,ai};
enum class ControlAccess:uint8_t {owned,any};
struct UniverseConfig {
    uint64_t universe_id=0,seed=0;
    int64_t sector_size=0,min_planet_distance=0;
    uint32_t sector_radius=0,min_planets_per_sector=0,max_planets_per_sector=0;
    uint32_t home_type_id=0;
    PlanetTypes types;
    uint32_t public_lines=1,space_count=0,interior_count=0,dungeon_count=0;
    uint32_t max_owned_planets=2;
    uint64_t purchase_price=10,declaration_wait_ticks=0;
    uint32_t line_capacity=128;
    uint32_t boss_delay_ticks=0,boss_phase_ticks=0,minimum_credit=0,casino_fee=0;
    uint32_t police_delay_ticks=300,police_count=2,police_level=1,police_strength=1;
    bool allow_claim=true,allow_relocation=true,allow_abandon=true,allow_transfer=false;
    bool create_character_on_login=true,auto_claim_spawn=true,allow_cross_universe=false;
    DisconnectPolicy on_disconnect=DisconnectPolicy::despawn;
    ControlAccess control_access=ControlAccess::owned;
};
UniverseConfig load_universe_config(const std::filesystem::path& path);
bool valid_character_key(std::string_view key) noexcept;
// 业务规则只对领域事实作决策，不拥有角色资产、场景实例或网络连接。
class GameRules {
public:
    explicit GameRules(UniverseConfig config):config_(std::move(config)){}
    const UniverseConfig& config()const noexcept{return config_;}
    void replace(UniverseConfig config){config_=std::move(config);}
    bool can_place_planet(const WorldDirectory&,uint64_t,PlanetPlacement)const;
    bool can_control(const WorldDirectory&,uint64_t player,uint64_t character)const noexcept;
    uint64_t choose_character(const WorldDirectory&,uint64_t player)const noexcept;
    std::optional<InstanceAddress> choose_spawn(const WorldDirectory&,const std::optional<CharacterLocation>& last={})const;
    // 0 表示不必释放旧家园；nullopt 表示拒绝本次认领。
    std::optional<uint64_t> plan_claim(const WorldDirectory&,uint64_t player,uint64_t planet)const;
    bool can_abandon(const WorldDirectory&,uint64_t player,uint64_t planet)const noexcept;
    bool can_transfer(const WorldDirectory&,uint64_t planet,uint64_t from,uint64_t to)const noexcept;
    bool can_travel(const WorldDirectory&,InstanceAddress from,InstanceAddress to)const noexcept;
    bool should_sleep(InstanceActivity activity,bool occupied)const noexcept{return activity==InstanceActivity::on_demand&&!occupied;}
    void populate(WorldDirectory&,uint64_t universe)const;
private:
    UniverseConfig config_;
};
}
