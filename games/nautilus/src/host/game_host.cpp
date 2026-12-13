#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <random>
#include <stdexcept>

namespace nautilus {
GameHost::~GameHost()=default;
GameHost::GameHost(const std::filesystem::path& root,uint64_t next_item_id,EntityId next_entity_id)
    :GameHost(root,next_item_id,next_entity_id,ConfigScope(root,load_documents(root))){}
GameHost::GameHost(const std::filesystem::path& root,uint64_t next_item_id,EntityId next_entity_id,const ConfigScope& scope)
    :root_(root),documents_(scope.documents()),rules_(load_universe_config(root)),entities_(std::make_shared<EntityRegistry>(next_entity_id)),detached_(root,load_game_config(root),item_ids_){
    services_=std::make_unique<WorldServices>(*this);
    scenes_.on_surface_activation([this](SurfaceScene& scene){services_->restore_ground(scene);});
    if(!item_ids_->initialize(next_item_id))throw std::invalid_argument("无效的物品编号水位");
    // 世界身份用于重连和待提交操作隔离，不承担登录认证。
    std::random_device random;constexpr char hex[]="0123456789abcdef";world_identity_.reserve(32);
    for(int i=0;i<16;++i){const auto byte=random()&255;world_identity_.push_back(hex[byte>>4]);world_identity_.push_back(hex[byte&15]);}
}
namespace {
template<class Map> uint64_t next_id(const Map& values,uint64_t first=1){
    while(values.contains(first)&&first<9007199254740991ULL)++first;
    if(values.contains(first)||!first||first>9007199254740991ULL)throw std::overflow_error("实体编号耗尽");
    return first;
}
void ensure(bool ok){if(!ok)throw std::runtime_error("实体或关系创建失败");}
}
std::unique_ptr<GameHost> GameHost::create_local(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t planet_type_id,bool starter_kit){
    // 本地玩法是显式组合预设，宿主构造不创建任何实体。
    auto host=std::make_unique<GameHost>(root);
    host->bootstrap_world(seed,planet_id,planet_type_id);
    ensure(host->create_player(player_id));ensure(host->create_character(player_id,nullptr,false));
    ensure(host->assign_character_owner(player_id,player_id));
    if(starter_kit)ensure(host->grant_starter_items(player_id));
    if(host->rules_.config().auto_claim_spawn)host->claim_planet(player_id,planet_id);
    const auto universe=host->rules_.config().universe_id;
    ensure(host->attach_player(player_id,player_id,{universe,host->directory_.spawn(universe)}).has_value());
    ensure(host->select_local_view(player_id));
    return host;
}

void GameHost::bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t planet_type_id){
    const auto universe=rules_.config().universe_id;
    if(!planet_type_id)planet_type_id=rules_.config().home_type_id;
    if(!rules_.config().types.contains(planet_type_id))throw std::invalid_argument("未知的家园星球类型");
    ensure(create_universe(universe,rules_.config().seed));
    // 原点保留给黑洞。生成器在另两轴上均预留最小间距，出生星沿 X 轴偏移。
    ensure(create_planet({planet_id,seed,planet_type_id}));
    ensure(place_planet(planet_id,{universe,rules_.config().min_planet_distance,0,0}));
    const auto scene=next_id(directory_.instances());
    const auto definition=next_id(directory_.definitions());
    ensure(define_scene({definition}));ensure(create_instance(scene,definition));ensure(mount_instance(scene,{universe,planet_id}));ensure(set_spawn(universe,scene));
    rules_.populate(directory_,universe);
    // 中心城直接挂在星系，和星球上的室内实例分开寻址。
    const auto city=next_id(directory_.instances()),hall=next_id(directory_.definitions());
    ensure(define_scene({hall,SceneKind::interior})&&create_instance(city,hall)&&mount_instance(city,{universe,0}));
    services_->schedule_boss();
    using Kind=business::civilization::city_services::Kind;
    uint64_t venue=0;
    for(auto kind:{Kind::port,Kind::market,Kind::quests,Kind::property,Kind::bank,Kind::guild,
                   Kind::clinic,Kind::research,Kind::casino,Kind::exhibition})
        ensure(services_->publish_venue({++venue,kind,{universe,city},kind==Kind::casino?rules_.config().casino_fee:0,1,true}));

    // 公共星的共享室内作为空间站，不占用任何可购星球的实例。
    uint64_t space=0,station=0,surface=0;
    for(const auto& [id,mount]:directory_.mounts()){
        if(mount.universe_id!=universe)continue;
        const auto kind=directory_.kind(id);
        if(!space&&kind==SceneKind::space)space=id;
        if(!mount.planet_id||!directory_.planets().at(mount.planet_id).public_access)continue;
        if(!station&&kind==SceneKind::interior)station=id;
        if(!surface&&kind==SceneKind::surface)surface=id;
    }
    if(space&&station&&surface){
        uint64_t route=WorldServices::shuttle_id;
        ensure(services_->create_ship(WorldServices::shuttle_id,{universe,city},2));
        auto leg=[&](uint64_t from,uint64_t to){
            ensure(services_->set_route(++route,{universe,from},{universe,to},1,0));
        };
        leg(city,space);
        leg(space,station);
        leg(station,surface);
        leg(surface,space);
        leg(space,city);
    }
}
void GameHost::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    auto candidate=documents_;
    const auto category=candidate.reload(root,path);
    publish_rules(category,std::move(candidate),validate_only);
}

void GameHost::apply_section(std::string_view key,std::string_view yaml,bool validate_only){
    auto candidate=documents_;
    const auto category=candidate.update(key,yaml);
    publish_rules(category,std::move(candidate),validate_only);
}

void GameHost::publish_rules(const std::string& category,ConfigDocuments candidate,bool validate_only){
    scenes_.require_idle();
    const ConfigChange change{category,documents_.rules.at(category),candidate.rules.at(category)};
    if(!change.changed(category)){
        // 显式覆盖可能与继承值相同，仍须保留，供下次修改父模板时使用。
        if(!validate_only)documents_=std::move(candidate);
        return;
    }
    ConfigScope scope(root_,candidate);
    const auto& root=root_;
    if(change.changed("world.universe")||change.changed("activities.instance"))
        throw std::invalid_argument("宇宙生成和副本布局只能在创建世界时设置");
    auto rules=load_universe_config(root);
    for(const auto& [player,record]:directory_.players())
        if(directory_.owned_count(player)>rules.max_owned_planets)throw std::runtime_error("现有星球归属超过新规则上限");
    const GameRules proposed(rules);
    for(const auto& [player,binding]:online_)if(!proposed.can_control(directory_,player,binding.character_id))
        throw std::runtime_error("已有角色控制关系与新规则不相容");
    OrganizationView organizations;
    if(change.changed("community.organization"))organizations=prepare_organizations(root,*organizations_);
    const auto profile=load_game_config(root);
    const bool assets=change.category=="items"||change.category=="progression"||
        change.category=="trade"||change.category=="activities";
    if(assets||change.category=="industry"){
        // 休眠实例也必须能恢复，避免发布后才发现物品、容量或生产任务不相容。
        const auto persisted=save();
        GameHost::restore(root,persisted,false);
    }
    std::vector<std::pair<SceneRuntime*,SceneIndex>> prepared;
    const auto performance=load_performance_config(root);
    if(change.changed("motion.spatial")||change.changed("runtime.simulation")){
        scenes_.for_each_active([&](uint64_t id){
            auto& scene=runtime(id);
            auto& cells=prepared.emplace_back(&scene,scene.cells_).second;
            if(!cells.apply_config({performance.cell_m,performance.spatial_index}))
                throw std::runtime_error("空间网格配置与当前场景不相容");
        });
    }
    // 所有域先通过同一候选快照的检查，再在帧边界统一发布。
    auto apply=[&](bool check){
        if(assets){
            detached_.apply_rules(root,change,profile,check);
            scenes_.apply_asset_rules(root,change,profile,check);
        }
        scenes_.apply_rules(root,change,profile,rules.types,check);
    };
    apply(true);
    if(validate_only)return;
    apply(false);
    if(organizations){
        organizations_=std::move(organizations);
        scenes_.publish_organizations(organizations_);
    }
    if(change.changed("motion.movement"))scenes_.for_each_active([&](uint64_t id){runtime(id).apply_motion(profile);});
    for(auto& [scene,cells]:prepared){
        scene->cells_=std::move(cells);
        scene->scheduler_=SystemScheduler(performance);
    }
    rules_.replace(std::move(rules));
    detached_.set_creation_profile(profile);
    documents_=std::move(candidate);
}

uint64_t GameHost::identify_player(const std::string& key){
    if(!valid_character_key(key))return 0;
    auto player=directory_.player_for(key);
    if(!player){player=next_id(directory_.players());if(!create_player(player,key))return 0;}
    return player;
}
std::optional<GameHost::Binding> GameHost::connect_player(const std::string& key){
    const auto player=identify_player(key);if(!player)return {};
    if(online_.contains(player))return {};
    auto character=rules_.choose_character(directory_,player);
    if(!character&&!rules_.config().create_character_on_login)return {};
    if(!character){character=next_id(directory_.characters());if(!create_character(character)||!assign_character_owner(player,character))return {};}
    if(auto at=residence(character);at&&instance_busy(at->instance_id))return {};
    const auto last=character_location(character);
    const auto address=login_address(key);
    if(!address||instance_busy(address->instance_id))return {};
    std::optional<Binding> binding;
    try{binding=attach_player(player,character,*address);}catch(const std::runtime_error&){return {};}
    // 出生时自动认领是可选规则，失败不撤销已提交的角色绑定。
    if(binding&&rules_.config().auto_claim_spawn&&!last&&!directory_.home(player)){
        const auto planet=directory_.mounts().at(address->instance_id).planet_id;
        if(planet&&!directory_.owner(planet))try{claim_planet(player,planet);}catch(const std::exception&){}
    }
    return binding;
}

std::optional<InstanceAddress> GameHost::login_address(const std::string& key)const{
    const auto player=directory_.player_for(key);
    const auto character=player?rules_.choose_character(directory_,player):0;
    // 仅查询目录，避免登录排队时读取工作线程持有的角色位姿。
    if(auto at=residence(character))return at;
    const auto last=character_location(character);
    const auto spawn=rules_.choose_spawn(directory_,last);
    if(!spawn||last||directory_.kind(spawn->instance_id)!=SceneKind::surface)return spawn;
    return destination(spawn->universe_id,directory_.mounts().at(spawn->instance_id).planet_id,0,player);
}
}
