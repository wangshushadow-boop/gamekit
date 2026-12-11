#pragma once
#include "nautilus/world_directory.hpp"
#include <filesystem>
namespace nautilus {
enum class DisconnectPolicy:uint8_t {despawn,keep,ai};
enum class FacilityAccess:uint8_t {owner,all};
enum class ControlAccess:uint8_t {owned,any};
struct UniverseConfig {
    uint64_t universe_id=0,seed=0;
    int64_t sector_size=0,min_planet_distance=0;
    uint32_t sector_radius=0,min_planets_per_sector=0,max_planets_per_sector=0;
    std::array<uint32_t,4> planet_weights{};
    uint32_t max_owned_planets=1;
    bool allow_claim=true,allow_relocation=true,allow_abandon=true,allow_transfer=false;
    bool create_character_on_login=true,auto_claim_spawn=true,allow_cross_universe=false;
    DisconnectPolicy on_disconnect=DisconnectPolicy::despawn;
    FacilityAccess facility_access=FacilityAccess::owner;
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
    std::optional<SceneAddress> choose_spawn(const WorldDirectory&,const std::optional<CharacterLocation>& last={})const;
    // 0 表示不必释放旧家园；nullopt 表示拒绝本次认领。
    std::optional<uint64_t> plan_claim(const WorldDirectory&,uint64_t player,uint64_t planet)const;
    bool can_abandon(const WorldDirectory&,uint64_t player,uint64_t planet)const noexcept;
    bool can_transfer(const WorldDirectory&,uint64_t planet,uint64_t from,uint64_t to)const noexcept;
    bool can_travel(const WorldDirectory&,SceneAddress from,SceneAddress to)const noexcept;
    bool should_sleep(SceneActivity activity,bool occupied)const noexcept{return activity==SceneActivity::on_demand&&!occupied;}
    static bool may_use_facility(FacilityAccess access,uint64_t owner,uint64_t player)noexcept{
        return player&&(access==FacilityAccess::all||player==owner);
    }
    void populate(WorldDirectory&,uint64_t universe)const;
private:
    UniverseConfig config_;
};
}
