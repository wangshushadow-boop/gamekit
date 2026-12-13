#include "nautilus/game_host.hpp"
#include <random>
#include <stdexcept>

namespace nautilus {
GameHost::GameHost(const std::filesystem::path& root,uint64_t next_item_id,EntityId next_entity_id)
    :root_(root),rules_(load_universe_config(root/"config/world/universe.yaml")),entities_(std::make_shared<EntityRegistry>(next_entity_id)),detached_(root,load_game_config(root),item_ids_){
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
std::unique_ptr<GameHost> GameHost::create_local(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit){
    // 本地玩法是显式组合预设，宿主构造不创建任何实体。
    auto host=std::make_unique<GameHost>(root);
    host->bootstrap_world(seed,planet_id,style);
    ensure(host->create_player(player_id));ensure(host->create_character(player_id,nullptr,false));
    ensure(host->assign_character_owner(player_id,player_id));
    if(starter_kit)ensure(host->grant_starter_items(player_id));
    if(host->rules_.config().auto_claim_spawn)host->claim_planet(player_id,planet_id);
    const auto universe=host->rules_.config().universe_id;
    ensure(host->attach_player(player_id,player_id,{universe,host->directory_.spawn(universe)}).has_value());
    ensure(host->select_local_view(player_id));
    return host;
}

void GameHost::bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t style){
    const auto universe=rules_.config().universe_id;
    ensure(create_universe(universe,rules_.config().seed));
    ensure(create_planet({planet_id,seed,style}));ensure(place_planet(planet_id,{universe,0,0,0}));
    const auto scene=next_id(directory_.instances());
    const auto definition=next_id(directory_.definitions());
    ensure(define_scene({definition}));ensure(create_instance(scene,definition));ensure(mount_instance(scene,{universe,planet_id}));ensure(set_spawn(universe,scene));
    rules_.populate(directory_,universe);
}
void GameHost::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    scenes_.require_idle();
    if(path=="config/world/universe.yaml"){
        const auto next=load_universe_config(root/path);
        for(const auto& [player,record]:directory_.players())
            if(directory_.owned_count(player)>next.max_owned_planets)throw std::runtime_error("现有星球归属超过新规则上限");
        const GameRules candidate(next);
        for(const auto& [player,binding]:online_)if(!candidate.can_control(directory_,player,binding.character_id))
            throw std::runtime_error("已有角色控制关系与新规则不相容");
        if(!validate_only){
            rules_.replace(next);
        }
        return;
    }
    const auto parent=std::filesystem::path(path).parent_path();
    if(parent=="config/actors/characters"||parent=="config/items/definitions"||parent=="config/items/equipment"||path=="config/economy/shop.yaml"){
        // 先验证存档和所有运行域，再向未驻留角色域和活动场景发布模板。
        auto persisted=save();
        try{GameHost::restore(root,persisted,false);}
        catch(const std::exception&){throw std::runtime_error("此修改与现有角色或世界资产不相容");}
        detached_.apply_rules(root,path,true);
        scenes_.apply_asset_rules(root,path,true);
        if(!validate_only){
            detached_.apply_rules(root,path,false);
            scenes_.apply_asset_rules(root,path,false);
            root_=root;
        }
        return;
    }
    if(path=="config/runtime/performance.yaml"){
        const auto config=load_performance_config(root/path);
        if(validate_only)return;
        // 在帧间一次性发布新网格，保留全部图层和在途实体。
        std::vector<std::pair<SceneRuntime*,SceneIndex>> prepared;
        scenes_.for_each_active([&](uint64_t id){
            auto& scene=runtime(id);
            auto& cells=prepared.emplace_back(&scene,scene.cells_).second;
            if(!cells.apply_config({config.cell_m,config.spatial_index}))
                throw std::runtime_error("空间网格配置与当前场景不相容");
        });
        for(auto& [scene,cells]:prepared){
            scene->cells_=std::move(cells);
            scene->scheduler_=SystemScheduler(config);
        }
    }else scenes_.apply_rules(root,path,validate_only);
    if(!validate_only){
        if(path==world_config_path)detached_.set_creation_profile(load_game_config(root));
        root_=root;
    }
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
