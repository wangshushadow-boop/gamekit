#pragma once
#include "scene_manager.hpp"
#include "gamekit/profession/profession.hpp"
#include "nautilus/rules/config_document.hpp"
#include "gamekit/simulation/clock.hpp"
#include <functional>
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <span>
namespace nautilus {
// 客户端星图投影，坐标和所有权由独立关系生成。
struct PlanetEntry {nautilus_planet_record data{};bool accessible=false;};
// 单进程游戏宿主：组合独立目录、角色域、活动场景与游戏规则。
// GameHost 是 C ABI/网络的应用服务，不是必须拥有玩家或星球的实体。
class WorldServices;
class GameHost {
public:
    explicit GameHost(const std::filesystem::path& root,uint64_t next_item_id=1,EntityId next_entity_id=1);
    static std::unique_ptr<GameHost> create_local(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t planet_type_id,bool starter_kit=false);
    ~GameHost();
    using Binding=InstanceBinding;
    WorldServices& services()noexcept{return *services_;}
    const WorldServices& services()const noexcept{return *services_;}
    bool practice_profession(const Binding&,gamekit::profession::Definition definition,int64_t amount,uint64_t serial);
    std::optional<gamekit::profession::Progress> profession_progress(uint64_t character,uint64_t profession)const;
    const auto& online_players()const noexcept{return online_;}
    // 管理命令只允许操作当前绑定与同实例的非玩家角色，不占用玩家输入序号。
    bool grant_item(const Binding&,std::string_view definition,uint32_t count);
    bool grant_gold(const Binding&,uint64_t count);
    bool set_health(const Binding&,EntityId entity,double hp);
    bool reset_quests(const Binding&);
    bool relocate_player(const Binding&,Vec3 position);
    bool advance_time(uint64_t tick);
    // 单一资产日志：客户端请求 serial>0，模拟产生的事务 serial=0；事务 ID 全局单调。
    struct AssetTransaction {uint64_t id=0,player=0,character=0,serial=0,tick=0;InstanceAddress address;AssetWriteScope scope;std::string request;int32_t result=0;};
    const AssetTransaction* asset_receipt(uint64_t player,uint64_t serial=0)const noexcept;
    int32_t replay_asset(const Binding& binding,uint64_t serial,InstanceAddress address,std::string_view request)const;
    int32_t transact_asset(const Binding& binding,uint64_t sequence,uint64_t serial,std::string request,
        const asset::Request& command,bool& committed);
    // 世界请求与资产请求共用玩家序号。仅新请求执行回调，换场仍按原地址记账。
    int32_t transact_world(const Binding& binding,uint64_t serial,std::string request,
        const std::function<bool()>& apply,bool& committed);
    bool post_motion(const Binding& binding,uint64_t sequence,input::Command command);
    int32_t dispatch_input(const Binding& binding,uint64_t sequence,input::Command command);
    const OrganizationManager& organizations()const noexcept{return *organizations_;}
    nautilus_error organization_action(uint64_t player,uint32_t op,uint64_t target,uint32_t rights);
    const WorldDirectory& directory()const noexcept{return directory_;}
    bool create_universe(uint64_t id,uint64_t seed);
    bool create_planet(PlanetRecord record);
    bool define_scene(SceneDefinition definition){return directory_.add(definition);}
    bool remove_definition(uint64_t id){return directory_.remove_definition(id);}
    bool create_instance(uint64_t id,uint64_t scene_id,const std::optional<SurfaceInstanceData>& surface={});
    bool create_player(uint64_t id,std::string login_key={});
    std::optional<EntityRecord> entity(EntityId id)const{return entities_->lookup(id);}
    EntityId character_entity(uint64_t id)const{return directory_.characters().at(id).entity_id;}
    using Drop=WorldDrop;
    EntityId spawn_drop(InstanceAddress owner,Drop data);
    const Drop* drop(EntityId id)const;
    bool move_drop(EntityId id,InstanceAddress source,InstanceAddress target,ScenePlacement placement);
    bool destroy_drop(EntityId id,InstanceAddress owner);
    bool create_character(uint64_t id,const CharacterData* saved=nullptr,bool starter=true);
    bool assign_character_owner(uint64_t player,uint64_t character);
    bool unassign_character_owner(uint64_t character);
    bool place_character(uint64_t character,InstanceAddress address,const std::optional<ScenePlacement>& pose={},ControllerKind kind=ControllerKind::none);
    bool remove_character_from_scene(uint64_t character);
    bool set_character_controller(uint64_t character,ControllerKind kind);
    std::optional<Binding> control_character(uint64_t player,uint64_t character);
    bool release_player_control(uint64_t player,ControllerKind next=ControllerKind::none);
    bool place_planet(uint64_t planet,PlanetPlacement at);
    bool unplace_planet(uint64_t planet);
    bool mount_instance(uint64_t scene,InstanceMount mount);
    bool unmount_instance(uint64_t scene);
    bool set_home(uint64_t player,uint64_t planet){return directory_.set_home(player,planet);}
    void clear_home(uint64_t player){directory_.clear_home(player);}
    bool set_spawn(uint64_t universe,uint64_t scene){return directory_.set_spawn(universe,scene);}
    void clear_spawn(uint64_t universe){directory_.clear_spawn(universe);}
    bool claim_planet(uint64_t player,uint64_t planet);
    bool abandon_planet(uint64_t player,uint64_t planet);
    bool transfer_planet(uint64_t planet,uint64_t from,uint64_t to);
    bool destroy_universe(uint64_t id){return directory_.remove_universe(id);}
    bool destroy_planet(uint64_t id);
    bool destroy_instance(uint64_t id);
    bool destroy_player(uint64_t id);
    bool destroy_character(uint64_t id);
    void bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t planet_type_id);
    bool set_instance_activity(uint64_t id,InstanceActivity activity){return scenes_.set_activity(id,activity);}
    bool activate_instance(InstanceAddress address){return scenes_.activate(address);}
    bool deactivate_instance(uint64_t id){return scenes_.deactivate(id);}
    std::optional<Binding> attach_player(uint64_t player,uint64_t character,InstanceAddress address);
    void apply_section(std::string_view key,std::string_view yaml,bool validate_only);
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    const auto& data_root()const noexcept{return root_;}
    bool has_local_view()const noexcept{return local_.has_value();}
    bool select_local_view(uint64_t player);
    SurfaceScene& local_surface(){return surface_scene(local_.value().address.instance_id);}
    const SurfaceScene& local_surface()const{return surface_scene(local_.value().address.instance_id);}
    // 当前地表表现适配器只获得具体的玩法/查询接口，不获得关系写入权限。
    SurfaceScene& surface_scene(uint64_t id){return dynamic_cast<SurfaceScene&>(runtime(id));}
    const SurfaceScene& surface_scene(uint64_t id)const{return dynamic_cast<const SurfaceScene&>(runtime(id));}
    CharacterData capture_character(uint64_t id)const;
    std::optional<CharacterLocation> character_location(uint64_t id)const;
    bool grant_starter_items(uint64_t character);
    nautilus_universe_state state()const;
    std::vector<PlanetEntry> planets(uint64_t universe=0)const;
    bool get_weather(uint64_t id,nautilus_weather_state& out)const noexcept;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    uint32_t update(double elapsed_ms);
    void pause_local();
    nautilus_error travel(uint64_t id,uint32_t action);
    std::string save()const;
    // 仅供已有完整基线的持久层合并，正在模拟的场景沿用上一份事务快照。
    std::string checkpoint()const;
    // 服务器增量捕获：指定玩家时只读取相关角色、场景与本次回执；0 捕获全部驻留实例。
    std::string save_delta(uint64_t player=0,bool simulation_assets=false,std::span<const uint64_t> selected={})const;
    std::vector<uint64_t> simulation_asset_instances()const{
        std::vector<uint64_t> ids;
        for(auto tx:simulation_transactions_)ids.push_back(asset_transactions_.at(tx).address.instance_id);
        return ids;
    }
    bool has_simulation_assets()const noexcept{return !simulation_transactions_.empty();}
    const std::string& world_identity()const noexcept{return world_identity_;}
    uint64_t universe_id()const noexcept{return local_?local_->address.universe_id:rules_.config().universe_id;}
    // 联机宿主的采样回调必须支持并发只读访问。0 自动选取线程数，1 使用单工作线程。
    void start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user,unsigned workers=0);
    uint64_t identify_player(const std::string& login_key);
    std::optional<Binding> connect_player(const std::string& login_key);
    bool disconnect_player(const Binding& binding);
    std::optional<Binding> move_player(Binding binding,InstanceAddress destination);
    std::optional<std::vector<Binding>> move_group(std::span<const Binding> members,InstanceAddress destination);
    // 两类入口互斥：星球按人数分线，指定实例仅允许目录已公开的入口。
    std::optional<InstanceAddress> destination(uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player)const;
    const SceneRuntime& instance_view(uint64_t id)const{return runtime(id);}
    size_t schedule_host();
    std::vector<uint64_t> collect_host(bool wait=false);
    bool instance_busy(uint64_t id)const noexcept{return scenes_.busy(id);}
    std::optional<InstanceAddress> login_address(const std::string& key)const;
    bool idle()const noexcept{return scenes_.idle();}
    nautilus_error enable_native_physics(){return scenes_.enable_native_physics();}
    bool uses_native_physics()const noexcept{return scenes_.uses_native_physics();}
    static std::unique_ptr<GameHost> restore(const std::filesystem::path& root,std::string_view text,bool select_local=true);
private:
    friend class WorldServices;
    void advance_services();
    CharacterDomain* writable_character(const Binding&);
    std::optional<std::vector<Binding>> transfer_group(std::span<const Binding>,InstanceAddress);
    std::unique_ptr<WorldServices> services_;
    bool add_character(uint64_t id,const CharacterData* saved,bool starter,EntityId restored=0);
    SceneRuntime& runtime(uint64_t id){return scenes_.at(id);}
    const SceneRuntime& runtime(uint64_t id)const{return scenes_.at(id);}
    std::string world_identity_;
    std::filesystem::path root_;
    void publish_rules(const std::string& category,ConfigDocuments candidate,bool validate_only);
    ConfigDocuments documents_;
    GameHost(const std::filesystem::path&,uint64_t,EntityId,const ConfigScope&);
    GameRules rules_;
    ItemIds item_ids_=std::make_shared<gamekit::inventory::ItemIdSequence>();
    WorldEntities entities_;
    std::map<EntityId,Drop> drops_;
    bool valid_drop(uint64_t instance,const Drop& data)const;
    CharacterDomain detached_;
    OrganizationView organizations_=std::make_shared<const OrganizationManager>(organization_rules(root_));
    int32_t transact_request(const Binding&,uint64_t serial,std::string request,AssetWriteScope scope,
        const std::function<int32_t()>& apply,bool& committed);
    void record_changes(InstanceAddress address,std::vector<AssetChange> entries);
    std::optional<InstanceAddress> residence(uint64_t character)const noexcept;
    WorldDirectory directory_;
    uint64_t tick_=0;
    gamekit::simulation::Clock clock_{simulation_hz,catch_up_steps};
    std::map<uint64_t,CharacterLocation> locations_;
    bool current(const Binding& binding)const noexcept;
    uint64_t generation_=0;
    std::map<uint64_t,Binding> online_;
    std::map<uint64_t,AssetTransaction> asset_transactions_;
    std::map<uint64_t,std::map<uint64_t,uint64_t>> asset_receipt_index_; // 从唯一日志重建，不单独存档
    std::vector<uint64_t> simulation_transactions_;
    SceneManager scenes_{root_,documents_,directory_,rules_,tick_,item_ids_,entities_,drops_};
    std::optional<Binding> local_; // 仅本地表现选择
};
}
