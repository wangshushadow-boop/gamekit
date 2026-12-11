#pragma once
#include "nautilus_game.hpp"
#include <memory>
#include <map>
#include <optional>
#include <string>

namespace nautilus {
struct UniverseConfig {
    uint64_t universe_id,seed;
    int64_t sector_size,min_planet_distance;
    uint32_t sector_radius,min_planets_per_sector,max_planets_per_sector;
    std::array<uint32_t,4> planet_weights;
    bool allow_claim,allow_relocation,allow_abandon;
};
UniverseConfig load_universe_config(const std::filesystem::path& path);
bool valid_character_key(std::string_view key) noexcept;
struct SceneAddress {
    uint64_t universe_id=0,scene_id=0;
    bool operator==(const SceneAddress&) const = default;
};
struct PlanetEntry {
    nautilus_planet_record data{};
    std::optional<PlanetProgress> progress;
    PlanetGeneration generation;
};
class Universe {
public:
    struct HostInit {};
    Universe(HostInit,const std::filesystem::path& root,uint32_t seed,uint64_t founder_id,uint64_t planet_id,uint32_t style);
    Universe(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit=false);
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    bool at_home()const noexcept{return current_id_==home_id_;}
    const auto& data_root()const noexcept{return root_;}
    Game& game(){return *scenes_.at(current_id_);}
    const Game& game()const{return *scenes_.at(current_id_);}
    nautilus_universe_state state()const noexcept;
    std::span<const PlanetEntry> planets()const noexcept{return planets_;}
    bool get_weather(uint64_t id,nautilus_weather_state& out)const noexcept;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    uint32_t update(double elapsed_ms);
    nautilus_error travel(uint64_t id,uint32_t action);
    std::string save()const;
    struct Binding { SceneAddress address; uint64_t session=0, player_id=0; };
    uint64_t universe_id() const noexcept { return config_.universe_id; }
    Game& scene(uint64_t id) { return *scenes_.at(id); }
    void start_host(const std::filesystem::path& root, nautilus_pose_sampler sampler, void* user);
    std::optional<Binding> connect_player(const std::string& login_key,bool may_bind_founder);
    void disconnect_player(uint64_t player);
    std::optional<Binding> move_player(uint64_t player, SceneAddress destination);
    void step_host();
    nautilus_error enable_planet_physics();
    bool uses_planet_physics()const noexcept{return physical_;}
    static std::unique_ptr<Universe> restore(const std::filesystem::path& root,std::string_view text,bool host=false);
private:
    PlanetEntry* find(uint64_t id) noexcept;
    const PlanetEntry* find(uint64_t id) const noexcept;
    void generate();
    void refresh_weather() noexcept;
    std::unique_ptr<Game> activate(const PlanetEntry&,const PlanetProgress*)const;
    bool physical_=false;
    std::filesystem::path root_;
    UniverseConfig config_;
    std::array<ClimateTemplate,4> climates_;
    uint64_t player_id_,initial_id_,home_id_,current_id_,tick_=0;
    std::map<std::string,uint64_t> characters_;
    uint32_t initial_seed_,initial_style_;
    std::array<PlanetGeneration,4> generation_defaults_;
    std::vector<PlanetEntry> planets_;
    std::map<uint64_t, std::unique_ptr<Game>> scenes_;
    std::map<uint64_t, Binding> online_;
    std::map<uint64_t, PlayerData> offline_;
    bool hosting_ = false;
    nautilus_pose_sampler host_sampler_ = nullptr;
    void* host_sampler_user_ = nullptr;
    std::optional<Binding> enter(uint64_t player, uint64_t scene, const PlayerData* saved);
    void sleep_if_empty(uint64_t scene);
    PlayerData player_data(Binding binding) const;
};
}
