#pragma once
#include "nautilus_game.hpp"
#include <memory>
#include <optional>
#include <string>

namespace nautilus {
struct UniverseConfig {
    uint64_t seed;
    int64_t sector_size,min_planet_distance;
    uint32_t sector_radius,min_planets_per_sector,max_planets_per_sector;
    std::array<uint32_t,4> planet_weights;
    bool allow_claim,allow_relocation,allow_abandon;
};
UniverseConfig load_universe_config(const std::filesystem::path& path);
struct PlanetEntry {
    nautilus_planet_record data{};
    std::optional<PlanetProgress> progress;
};
class Universe {
public:
    Universe(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style);
    Game& game() noexcept{return *active_;}
    const Game& game()const noexcept{return *active_;}
    nautilus_universe_state state()const noexcept;
    std::span<const PlanetEntry> planets()const noexcept{return planets_;}
    bool get_weather(uint64_t id,nautilus_weather_state& out)const noexcept;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action);
    uint32_t update(double elapsed_ms);
    nautilus_error travel(uint64_t id,uint32_t action);
    std::string save()const;
    static std::unique_ptr<Universe> restore(const std::filesystem::path& root,std::string_view text);
    // 旧版本存档仅允许导入刚创建的家园，不得覆盖运行中的多星球会话。
    bool can_import()const noexcept{return tick_==0&&current_id_==initial_id_&&home_id_==initial_id_&&planets_[0].data.status==NAUTILUS_PRIVATE;}
    void adopt(std::unique_ptr<Game> game);
private:
    PlanetEntry* find(uint64_t id) noexcept;
    const PlanetEntry* find(uint64_t id) const noexcept;
    void generate();
    void refresh_weather() noexcept;
    std::unique_ptr<Game> activate(const PlanetEntry&,const PlayerData&,const PlanetProgress*)const;
    std::filesystem::path root_;
    UniverseConfig config_;
    std::array<ClimateTemplate,5> climates_;
    uint64_t player_id_,initial_id_,home_id_,current_id_,tick_=0;
    uint32_t initial_seed_,initial_style_;
    std::vector<PlanetEntry> planets_;
    std::unique_ptr<Game> active_;
};
}
