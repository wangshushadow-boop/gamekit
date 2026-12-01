#pragma once
#include "nautilus_api.h"
#include "sphere.hpp"
#include "planet.hpp"
#include "weather.hpp"
#include "universe_types.hpp"
#include "gamekit/character/character_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/combat/combat_calculator.hpp"
#include "gamekit/ai/ai_calculator.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include <array>
#include <deque>
#include <filesystem>
#include <random>
#include <span>
#include <vector>

namespace nautilus {
struct Config {
    uint32_t schema_version=1;
    double radius,sprint_speed,crouch_speed,jump_speed,gravity,charge_height,guard_damage_factor,turn_speed,
        reach,regrow,rest,tool_windup,tool_recovery,windup,charge_speed;
    uint32_t bag_slots;
    uint64_t bag_weight_g,tool_bag_weight_g;
    uint64_t player_gold,merchant_gold;
    uint32_t merchant_berries,merchant_seeds,merchant_slots;
    uint64_t merchant_weight_g;
    double shop_reach;
    double day_length_s,resource_regrow_s;
    uint32_t bench_wood,cabin_wood,cabin_stone;
};
Config load_config(const std::filesystem::path& path);
class SimulationClock {
public:
    uint32_t accumulate(double elapsed_ms) noexcept;
    void reset() noexcept {accumulator_=0;}
private:
    double accumulator_=0;
};
class Game {
public:
    Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id=1,uint64_t planet_id=1,uint32_t style=NAUTILUS_LEGACY);
    Game(const Game&)=delete;
    Game& operator=(const Game&)=delete;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action);
    uint32_t update(double elapsed_ms);
    void pause();
    nautilus_snapshot snapshot() const;
    std::vector<nautilus_bush> bushes() const {return bushes_;}
    uint32_t read_events(std::span<nautilus_event> out);
    nautilus_save_header save() const;
    nautilus_shop_state shop() const;
    nautilus_save_v2_header save_v2() const;
    bool restore_shop(const nautilus_save_v2_header& save);
    nautilus_home_state home_state() const;
    std::span<const nautilus_building> buildings() const noexcept{return buildings_;}
    nautilus_save_v3_header save_v3() const;
    nautilus_save_v4_header save_v4() const;
    nautilus_planet_state planet_state() const;
    std::span<const nautilus_terrain_sample> terrain() const{return planet_.samples();}
    std::span<const nautilus_resource> resources() const{return resources_;}
    bool restore_planet(const nautilus_save_v4_header&);
    PlayerData capture_player() const;
    PlanetProgress capture_planet(uint64_t tick) const;
    bool restore_split(const PlayerData&,const PlanetProgress&);
    void set_environment(const WeatherFrame& frame) noexcept {environment_=frame;external_weather_=true;day_fraction_=frame.state.day_fraction;}
    void deny_action(){say(NAUTILUS_OWNERSHIP_REQUIRED);}
    bool restore_home(const nautilus_save_v3_header&,std::span<const nautilus_building>);
    // 仅用于刚构造的候选会话；C API 在恢复成功后才交换整个世界。
    bool restore_initial(const nautilus_save_header& save,std::span<const nautilus_bush> bushes);
private:
    struct Actor {
        Pose pose,nest;
        uint64_t id=0;
        uint32_t kind=NAUTILUS_PLAYER,mode=NAUTILUS_IDLE;
        double timer=0;
        size_t target=0;
    };
    uint64_t create_actor(uint32_t kind);
    void respawn(size_t actor);
    uint32_t berries() const;
    bool add_berry(uint32_t quantity=1);
    bool take_berry();
    uint32_t item_count(uint64_t bag,std::string_view item) const;
    bool take_item(uint64_t bag,std::string_view item);
    void trade(uint32_t action);
    bool restore_shop_data(const nautilus_save_v2_header&,uint32_t merchant_tool_stock);
    void equip_tool();
    void init_home();
    void update_home(double dt);
    void update_ecology(double dt);
    void init_resources();
    bool water_at(Vec3 p) const;
    uint32_t weather() const noexcept;
    void gather(uint32_t kind);
    void craft(uint32_t kind);
    void place_building(uint32_t kind);
    void remove_building();
    bool can_place(Vec3 p,uint32_t kind) const;
    bool building_blocks(Vec3 p,double margin=0) const;
    void say(uint32_t message);
    double distance(Vec3 a,Vec3 b) const {return angular(a,b)*config_.radius;}
    float roll();
    void interact();
    void plant();
    void attack();
    void jump();
    bool hit(size_t from,size_t to);
    void prepare(size_t beast,size_t target);
    void strike();
    void step(double dt);
    void update_animal(size_t index,double dt);
    Config config_;
    Planet planet_;
    gamekit::character::CharacterManager characters_;
    gamekit::inventory::InventoryManager inventory_;
    gamekit::equipment::EquipmentManager equipment_{characters_,inventory_};
    gamekit::economy::EconomyManager economy_;
    uint64_t player_wallet_=0,merchant_wallet_=0,merchant_bag_=0,next_request_=1;
    bool upgraded_=false;
    gamekit::combat::Rule rule_{};
    gamekit::ai::Rule forage_rule_{},follow_rule_{},rival_rule_{};
    std::mt19937 rng_;
    std::array<Actor,4> actors_{};
    uint64_t bag_=0,tool_bag_=0,tool_=0,tick_=0,friendship_=0;
    std::vector<nautilus_bush> bushes_;
    Vec3 rock_,home_;
    uint64_t player_id_,planet_id_,next_building_id_=1;
    double day_fraction_=.35;
    std::vector<nautilus_resource> resources_;
    double weather_time_s_=0;
    WeatherFrame environment_{};
    bool external_weather_=false;
    uint32_t collection_mask_=0;
    std::vector<nautilus_building> buildings_;
    double swing_=0,height_=0,vertical_speed_=0;
    uint32_t stance_=NAUTILUS_WALK,message_=NAUTILUS_WELCOME,flags_=0;
    int32_t walk_=0,steer_=0;
    std::deque<uint32_t> actions_;
    std::deque<nautilus_event> events_;
    SimulationClock clock_;
};
}
