#pragma once
#include "nautilus_game.hpp"
#include "game_rules.hpp"
#include <memory>
#include <map>
#include <optional>
#include <string>
namespace nautilus {
// 客户端星图投影，坐标和所有权由独立关系生成。
struct PlanetEntry {nautilus_planet_record data{};uint64_t scene_id=0;};
// 单进程游戏宿主：组合独立目录、角色域、活动场景与游戏规则。
// GameHost 是 C ABI/网络的应用服务，不是必须拥有玩家或星球的实体。
class GameHost {
public:
    explicit GameHost(const std::filesystem::path& root);
    static std::unique_ptr<GameHost> create_local(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit=false);
    struct Binding {SceneAddress address;uint64_t session=0,player_id=0,character_id=0;};
    const WorldDirectory& directory()const noexcept{return directory_;}
    bool create_universe(uint64_t id,uint64_t seed);
    bool create_planet(PlanetRecord record);
    bool create_scene(SceneRecord record);
    bool create_player(uint64_t id,std::string login_key={});
    bool create_character(uint64_t id,const CharacterData* saved=nullptr,bool starter=true);
    bool assign_character_owner(uint64_t player,uint64_t character);
    bool unassign_character_owner(uint64_t character);
    bool place_character(uint64_t character,SceneAddress address,const std::optional<ScenePose>& pose={},ControllerKind kind=ControllerKind::none);
    bool remove_character_from_scene(uint64_t character);
    bool set_character_controller(uint64_t character,ControllerKind kind);
    std::optional<Binding> control_character(uint64_t player,uint64_t character);
    bool release_player_control(uint64_t player,ControllerKind next=ControllerKind::none);
    bool place_planet(uint64_t planet,PlanetPlacement at);
    bool unplace_planet(uint64_t planet);
    bool mount_scene(uint64_t scene,SceneMount mount);
    bool unmount_scene(uint64_t scene);
    bool set_home(uint64_t player,uint64_t planet){return directory_.set_home(player,planet);}
    void clear_home(uint64_t player){directory_.clear_home(player);}
    bool set_spawn(uint64_t universe,uint64_t scene){return directory_.set_spawn(universe,scene);}
    void clear_spawn(uint64_t universe){directory_.clear_spawn(universe);}
    bool claim_planet(uint64_t player,uint64_t planet);
    bool abandon_planet(uint64_t player,uint64_t planet);
    bool transfer_planet(uint64_t planet,uint64_t from,uint64_t to);
    bool destroy_universe(uint64_t id){return directory_.remove_universe(id);}
    bool destroy_planet(uint64_t id){return directory_.remove_planet(id);}
    bool destroy_scene(uint64_t id);
    bool destroy_player(uint64_t id){return !online_.contains(id)&&directory_.remove_player(id);}
    bool destroy_character(uint64_t id);
    void bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t style);
    bool set_scene_activity(uint64_t id,SceneActivity activity);
    bool activate_scene(SceneAddress address);
    bool deactivate_scene(uint64_t id);
    std::optional<Binding> attach_player(uint64_t player,uint64_t character,SceneAddress address);
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    const auto& data_root()const noexcept{return root_;}
    bool has_local_view()const noexcept{return local_.has_value();}
    Game& game(){return scene(local_.value().address.scene_id);}
    const Game& game()const{return *scenes_.at(local_.value().address.scene_id);}
    nautilus_universe_state state()const;
    std::vector<PlanetEntry> planets(uint64_t universe=0)const;
    bool get_weather(uint64_t id,nautilus_weather_state& out)const noexcept;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    uint32_t update(double elapsed_ms);
    nautilus_error travel(uint64_t id,uint32_t action);
    std::string save()const;
    uint64_t universe_id()const noexcept{return local_?local_->address.universe_id:rules_.config().universe_id;}
    Game& scene(uint64_t id){return *scenes_.at(id);}
    void start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user);
    uint64_t identify_player(const std::string& login_key);
    std::optional<Binding> connect_player(const std::string& login_key);
    void disconnect_player(uint64_t player);
    std::optional<Binding> move_player(uint64_t player,SceneAddress destination);
    bool move_character(uint64_t character,SceneAddress destination);
    std::optional<Binding> visit_planet(uint64_t player,uint64_t universe,uint64_t planet);
    bool step_host();
    nautilus_error enable_planet_physics();
    bool uses_planet_physics()const noexcept{return physical_;}
    static std::unique_ptr<GameHost> restore(const std::filesystem::path& root,std::string_view text,bool select_local=true);
private:
    std::unique_ptr<Game> build_scene(SceneAddress address,bool validate_only=false)const;
    void sleep_if_idle(uint64_t scene);
    void refresh_owner(uint64_t planet);
    std::optional<CharacterLocation> character_location(uint64_t id)const;
    bool physical_=false;
    std::filesystem::path root_;
    GameRules rules_;
    std::shared_ptr<CharacterDomain> domain_;
    std::array<ClimateTemplate,4> climates_;
    std::array<PlanetGeneration,4> generation_defaults_;
    WorldDirectory directory_;
    uint64_t tick_=0;
    // 角色域持有资产；此处仅维护驻留关系和最后位置，不拥有角色数据。
    std::map<uint64_t,SceneAddress> residences_;
    std::map<uint64_t,CharacterLocation> locations_;
    std::map<uint64_t,Binding> online_;
    std::map<uint64_t,std::unique_ptr<Game>> scenes_;
    std::optional<Binding> local_; // 仅本地表现选择
    nautilus_pose_sampler host_sampler_=nullptr;
    void* host_sampler_user_=nullptr;
};
}
