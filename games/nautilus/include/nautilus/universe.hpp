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
    PlanetGeneration generation;
};
class Universe {
public:
    Universe(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit=false);
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    bool at_home()const noexcept{return current_id_==home_id_;}
    const auto& data_root()const noexcept{return root_;}
    Game& game() noexcept{return *active_;}
    const Game& game()const noexcept{return *active_;}
    nautilus_universe_state state()const noexcept;
    std::span<const PlanetEntry> planets()const noexcept{return planets_;}
    bool get_weather(uint64_t id,nautilus_weather_state& out)const noexcept;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    uint32_t update(double elapsed_ms);
    nautilus_error travel(uint64_t id,uint32_t action);
    std::string save()const;
    std::string save_shared()const;
    void resume_guests();
    nautilus_error enable_planet_physics();
    bool uses_planet_physics()const noexcept{return physical_;}
    static std::unique_ptr<Universe> restore(const std::filesystem::path& root,std::string_view text);
private:
    PlanetEntry* find(uint64_t id) noexcept;
    const PlanetEntry* find(uint64_t id) const noexcept;
    void generate();
    void refresh_weather() noexcept;
    std::unique_ptr<Game> activate(const PlanetEntry&,const PlayerData&,const PlanetProgress*)const;
    bool physical_=false;
    std::filesystem::path root_;
    UniverseConfig config_;
    std::array<ClimateTemplate,4> climates_;
    uint64_t player_id_,initial_id_,home_id_,current_id_,tick_=0;
    uint32_t initial_seed_,initial_style_;
    std::array<PlanetGeneration,4> generation_defaults_;
    std::vector<PlanetEntry> planets_;
    std::vector<PlayerData> offline_guests_;
    std::unique_ptr<Game> active_;
};
}
