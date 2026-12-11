#include "nautilus/universe.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>
#include <unordered_set>

namespace nautilus {
namespace {
void keys(const YAML::Node& n,std::initializer_list<const char*> expected){
    if(!n.IsMap()||n.size()!=expected.size())throw std::runtime_error("宇宙配置字段");
    std::unordered_set<std::string> seen(expected.begin(),expected.end());
    for(const auto& row:n)if(!seen.erase(row.first.as<std::string>()))throw std::runtime_error("宇宙配置未知或重复字段");
}
uint64_t bounded(const YAML::Node& n,uint64_t low,uint64_t high){
    if(!n.IsScalar()||n.Tag()!="?")throw std::runtime_error("宇宙配置数值");
    const auto v=n.as<uint64_t>();if(v<low||v>high)throw std::runtime_error("宇宙配置范围");return v;
}
uint64_t mix(uint64_t x) noexcept{
    x+=0x9e3779b97f4a7c15ULL;x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);
}
}
UniverseConfig load_universe_config(const std::filesystem::path& path){
    const auto n=YAML::LoadFile(path.string());
    keys(n,{"schema_version","generator_version","universe_id","seed","sector_size","min_planet_distance","sector_radius","min_planets_per_sector","max_planets_per_sector","planet_weights","ownership"});
    bounded(n["schema_version"],2,2);bounded(n["generator_version"],1,1);
    UniverseConfig c{};
    c.universe_id=bounded(n["universe_id"],1,9007199254740991ULL);
    c.seed=bounded(n["seed"],0,UINT64_MAX);c.sector_size=static_cast<int64_t>(bounded(n["sector_size"],400,1000000));
    c.min_planet_distance=static_cast<int64_t>(bounded(n["min_planet_distance"],1,c.sector_size/4));
    if(c.sector_size%4)throw std::runtime_error("区块边长必须为四的倍数");
    c.sector_radius=static_cast<uint32_t>(bounded(n["sector_radius"],1,2));
    c.min_planets_per_sector=static_cast<uint32_t>(bounded(n["min_planets_per_sector"],1,8));
    c.max_planets_per_sector=static_cast<uint32_t>(bounded(n["max_planets_per_sector"],c.min_planets_per_sector,8));
    const auto weights=n["planet_weights"];if(!weights.IsSequence()||weights.size()!=4)throw std::runtime_error("星球权重");
    for(size_t i=0;i<4;++i)c.planet_weights[i]=static_cast<uint32_t>(bounded(weights[i],1,10000));
    const auto o=n["ownership"];keys(o,{"max_owned_planets","allow_claim","allow_relocation","allow_abandon","allow_transfer","preserve_abandoned_world"});
    bounded(o["max_owned_planets"],1,1);
    if(o["allow_transfer"].as<bool>()||!o["preserve_abandoned_world"].as<bool>())throw std::runtime_error("首版所有权规则不支持此配置");
    c.allow_claim=o["allow_claim"].as<bool>();c.allow_relocation=o["allow_relocation"].as<bool>();c.allow_abandon=o["allow_abandon"].as<bool>();
    return c;
}
Universe::Universe(HostInit,const std::filesystem::path& root)
    :root_(root),config_(load_universe_config(root/"templates/universe.yaml")),domain_(std::make_shared<CharacterDomain>(root)){
    for(size_t i=0;i<climates_.size();++i)climates_[i]=load_planet_climate(root,static_cast<uint32_t>(i)+NAUTILUS_FOREST);
}
namespace {
template<class Map> uint64_t next_id(const Map& values,uint64_t first=1){
    while(values.contains(first)&&first<9007199254740991ULL)++first;
    if(values.contains(first)||!first||first>9007199254740991ULL)throw std::overflow_error("实体编号耗尽");
    return first;
}
void ensure(bool ok){if(!ok)throw std::runtime_error("实体或关系创建失败");}
}
Universe::Universe(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit)
    :Universe(HostInit{},root){
    // 本地入口只是组合预设。实体创建接口自身不自动创建任何依赖对象。
    bootstrap_world(seed,planet_id,style);
    ensure(create_player(player_id));ensure(create_character(player_id,nullptr,false));ensure(assign_character(player_id,player_id));
    if(starter_kit)ensure(domain_->grant_starter_items(detached_.at(player_id).actor));
    ensure(directory_.own_planet(planet_id,player_id));
    const auto address=SceneAddress{config_.universe_id,directory_.landing_scene(config_.universe_id,planet_id)};
    local_=attach_player(player_id,player_id,address);
    ensure(local_.has_value());
    game().bind_local(local_->session);
    hosting_=false;
}
bool Universe::create_universe(uint64_t id,uint64_t seed){return directory_.add(UniverseRecord{id,seed});}
bool Universe::create_planet(PlanetRecord v){return directory_.add(v);}
bool Universe::create_scene(SceneRecord v){return directory_.add(std::move(v));}
bool Universe::create_player(uint64_t id,std::string key){
    return (key.empty()||valid_character_key(key))&&directory_.add(PlayerRecord{id,std::move(key)});
}
bool Universe::create_character(uint64_t id,const CharacterData* saved,bool starter){
    if(!id||directory_.characters().contains(id))return false;
    auto handle=domain_->create(saved,starter);
    if(!handle)return false;
    try{
        if(!directory_.add(CharacterRecord{id})){domain_->destroy(*handle);return false;}
        detached_.emplace(id,*handle);
    }catch(...){directory_.remove_character(id);domain_->destroy(*handle);throw;}
    return true;
}
bool Universe::assign_character(uint64_t player,uint64_t character){return directory_.assign_character(character,player);}
bool Universe::unassign_character(uint64_t character){return detached_.contains(character)&&directory_.unassign_character(character);}
bool Universe::place_planet(uint64_t planet,PlanetPlacement at){
    // 目录几何限制属于规则，可按宇宙配置修改，不影响星球本身存在。
    for(const auto& [id,p]:directory_.placements())if(id!=planet&&p.universe_id==at.universe_id&&
        std::hypot(double(p.x)-double(at.x),double(p.y)-double(at.y),double(p.z)-double(at.z))<config_.min_planet_distance)return false;
    return directory_.place_planet(planet,at);
}
bool Universe::unplace_planet(uint64_t planet){return directory_.unplace_planet(planet);}
bool Universe::mount_scene(uint64_t scene,SceneMount mount){
    if(!directory_.mount(scene,mount))return false;
    try{
        const auto& record=directory_.scenes().at(scene);
        const SceneAddress address{mount.universe_id,scene};
        if(record.kind==SceneKind::surface&&record.progress&&!build_scene(address,true)){
            directory_.unmount(scene);return false;
        }
        if(record.activity==SceneActivity::always&&!activate_scene(address)){
            directory_.unmount(scene);return false;
        }
    }catch(...){directory_.unmount(scene);throw;}
    return true;
}
bool Universe::unmount_scene(uint64_t id){
    if(!directory_.mounts().contains(id))return false;
    if(scenes_.contains(id)&&!deactivate_scene(id))return false;
    for(const auto& [u,s]:directory_.spawns())if(s==id){directory_.clear_spawn(u);break;}
    std::erase_if(locations_,[&](const auto& row){return row.second.address.scene_id==id;});
    return directory_.unmount(id);
}
bool Universe::destroy_scene(uint64_t id){
    if(directory_.mounts().contains(id)||scenes_.contains(id))return false;
    return directory_.remove_scene(id);
}
bool Universe::destroy_character(uint64_t id){
    const auto it=detached_.find(id);
    if(it==detached_.end()||directory_.controller(id))return false;
    domain_->destroy(it->second);detached_.erase(it);locations_.erase(id);
    return directory_.remove_character(id);
}
void Universe::refresh_owner(uint64_t planet){
    for(const auto& [id,m]:directory_.mounts())if(m.planet_id==planet)
        if(const auto it=scenes_.find(id);it!=scenes_.end())it->second->set_planet_owner(directory_.owner(planet));
}
bool Universe::claim_planet(uint64_t player,uint64_t planet){
    if(!config_.allow_claim||!directory_.players().contains(player)||!directory_.planets().contains(planet))return false;
    if(directory_.owner(planet)==player)return true;
    const auto old=directory_.home(player);
    if(directory_.owner(planet)||(old&&!config_.allow_relocation))return false;
    // 先建立新归属，再解除原归属；失败不改变原家园。
    if(!directory_.own_planet(planet,player))return false;
    if(old){directory_.release_planet(old);refresh_owner(old);}
    refresh_owner(planet);return true;
}
bool Universe::abandon_planet(uint64_t player,uint64_t planet){
    if(!config_.allow_abandon||directory_.owner(planet)!=player||!player||!directory_.release_planet(planet))return false;
    refresh_owner(planet);return true;
}
void Universe::bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t style){
    const auto universe=config_.universe_id;
    ensure(create_universe(universe,config_.seed));
    ensure(create_planet({planet_id,seed,style}));ensure(place_planet(planet_id,{universe,0,0,0}));
    const auto scene=next_id(directory_.scenes());
    ensure(create_scene({scene}));ensure(mount_scene(scene,{universe,planet_id}));ensure(set_spawn(universe,scene));
    generate(universe);
}
nautilus_error Universe::enable_planet_physics(){
#ifdef NAUTILUS_PLANET_PHYSICS
    if(!physical_)for(auto& [id,scene]:scenes_)scene->enable_planet_physics();
    physical_=true;
    return NAUTILUS_OK;
#else
    return NAUTILUS_DENIED;
#endif
}
void Universe::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    if(path=="templates/universe.yaml"){
        const auto next=load_universe_config(root/path);
        if(hosting_ && next.universe_id!=universe_id())throw std::runtime_error("运行中的宇宙不能更改编号");
        if(!validate_only){
            config_.allow_claim=next.allow_claim;config_.allow_abandon=next.allow_abandon;
            config_.allow_relocation=next.allow_relocation;
        }
        return;
    }
    if(path=="world.yaml"||path=="templates/combat/actors.yaml"){
        auto next=generation_defaults_;
        if(path=="world.yaml"){
            const auto docs=YAML::LoadAllFromFile((root/path).string());
            if(docs.size()!=1)throw std::runtime_error("世界配置格式错误");
            const auto yaml=YAML::Dump(docs[0]);
            const auto selected=planet_world_settings(root/path);
            for(auto& defaults:next)defaults.world=selected;
            Game candidate(Game::SceneInit{},root,42,1,NAUTILUS_FOREST,next[0]);
            for(auto& [id,live]:scenes_)live->apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),true);
            if(!validate_only)for(auto& [id,live]:scenes_)live->apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),false);
        }else{
            const auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            for(auto& defaults:next)defaults.actors=yaml;
            Game candidate(Game::SceneInit{},root,42,1,NAUTILUS_FOREST,next[0]);
        }
        if(!validate_only){
            if(path=="world.yaml")domain_->set_creation_profile(load_config(root/path));
            generation_defaults_=std::move(next);root_=root;
        }
        return;
    }
    constexpr const char* styles[]={"forest","ocean","desert","snow"};
    for(uint32_t i=0;i<climates_.size();++i){
        if(path=="templates/planet/"+std::string(styles[i])+".yaml"){
            auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            auto next=generation_defaults_[i];next.terrain=yaml;
            Game candidate(Game::SceneInit{},root,42,1,i+NAUTILUS_FOREST,next);
            if(!validate_only)generation_defaults_[i]=std::move(next);
            return;
        }
        if(path!="templates/climate/"+std::string(styles[i])+".yaml")continue;
        auto next=load_planet_climate(root,i+NAUTILUS_FOREST);
        if(!validate_only){
            for(auto& [id,live]:scenes_)if(directory_.planets().at(directory_.mounts().at(id).planet_id).style==i+NAUTILUS_FOREST)live->set_climate(next);
            climates_[i]=std::move(next);root_=root;
        }
        return;
    }
    const auto parent=std::filesystem::path(path).parent_path();
    if(parent=="templates/character"||parent=="templates/inventory"||parent=="templates/equipment"||path=="templates/economy/shop.yaml"){
        // 共享模板只更新一次，并校验未挂载角色和休眠世界，不依赖在线场景。
        auto persisted=save();
        try{Universe::restore(root,persisted,true);}
        catch(const std::exception&){throw std::runtime_error("此修改与现有角色或世界资产不相容");}
        domain_->apply_rules(root,path,true);
        if(!validate_only){domain_->apply_rules(root,path,false);root_=root;}
        return;
    }
    auto next_root=root;
    if(path=="templates/combat/actions.yaml"||path=="templates/combat/weapons.yaml"||path=="templates/combat/geometry.yaml"){
        const auto docs=YAML::LoadAllFromFile((root/path).string());
        if(docs.size()!=1)throw std::runtime_error("需要一个战斗配置文档");
        const auto domain=path=="templates/combat/actions.yaml"?NAUTILUS_TUNING_ACTIONS:
            path=="templates/combat/weapons.yaml"?NAUTILUS_TUNING_WEAPONS:NAUTILUS_TUNING_GEOMETRY;
        const auto yaml=YAML::Dump(docs.front());
        for(auto& [id,live]:scenes_)live->apply_tuning(domain,yaml.c_str(),true);
        if(!validate_only)for(auto& [id,live]:scenes_)live->apply_tuning(domain,yaml.c_str(),false);
    }else{
        for(auto& [id,live]:scenes_)live->apply_rules(root,path,true);
        if(!validate_only)for(auto& [id,live]:scenes_)live->apply_rules(root,path,false);
    }
    if(!validate_only)root_.swap(next_root);
}
void Universe::generate(uint64_t universe){
    const auto radius=static_cast<int64_t>(config_.sector_radius),side=config_.sector_size,half=side/2;
    const auto jitter=std::min((half-config_.min_planet_distance)/2,side/4-config_.min_planet_distance);
    uint64_t candidate=1ULL<<40;
    uint32_t weight=0;for(auto w:config_.planet_weights)weight+=w;
    const auto seed=directory_.universes().at(universe).seed;
    for(int64_t z=-radius;z<=radius;++z)for(int64_t y=-radius;y<=radius;++y)for(int64_t x=-radius;x<=radius;++x){
        std::mt19937_64 rng(mix(seed^mix(static_cast<uint64_t>(x))^mix(static_cast<uint64_t>(y)+0x2311)^mix(static_cast<uint64_t>(z)+0x9812)));
        const uint32_t count=config_.min_planets_per_sector+static_cast<uint32_t>(rng()%(config_.max_planets_per_sector-config_.min_planets_per_sector+1));
        std::array<uint32_t,8> cells{0,1,2,3,4,5,6,7};
        for(size_t i=cells.size()-1;i>0;--i)std::swap(cells[i],cells[rng()%(i+1)]);
        auto offset=[&](uint32_t bit){return side/4+int64_t(bit)*half+static_cast<int64_t>(rng()%(2*jitter+1))-jitter;};
        for(uint32_t i=0;i<count;++i){
            const auto id=next_id(directory_.planets(),candidate);candidate=id+1;
            const auto cell=cells[i];auto pick=rng()%weight;uint32_t style=1;
            while(pick>=config_.planet_weights[style-1]){pick-=config_.planet_weights[style-1];++style;}
            const auto px=x*side+offset(cell&1),py=y*side+offset((cell>>1)&1),pz=z*side+offset((cell>>2)&1);
            ensure(create_planet({id,static_cast<uint32_t>(rng()),style,x==0&&y==0&&z==0&&i==0}));
            ensure(place_planet(id,{universe,px,py,pz}));
            const auto scene=next_id(directory_.scenes());
            ensure(create_scene({scene}));ensure(mount_scene(scene,{universe,id}));
        }
    }
}
std::vector<PlanetEntry> Universe::planets(uint64_t universe)const{
    if(!universe)universe=universe_id();
    std::vector<PlanetEntry> rows;
    for(const auto& [id,at]:directory_.placements())if(at.universe_id==universe){
        const auto& p=directory_.planets().at(id);const auto owner=directory_.owner(id);
        const auto status=p.public_access?NAUTILUS_PUBLIC:owner?NAUTILUS_PRIVATE:p.abandoned?NAUTILUS_ABANDONED:NAUTILUS_UNCLAIMED;
        rows.push_back({{id,owner,at.x,at.y,at.z,p.style,p.seed,static_cast<uint32_t>(status),0},directory_.landing_scene(universe,id)});
    }
    return rows;
}
nautilus_universe_state Universe::state()const{
    return {local_?local_->player_id:0,local_?directory_.home(local_->player_id):0,
        local_?directory_.mounts().at(local_->address.scene_id).planet_id:0,tick_,static_cast<uint32_t>(planets().size()),0};
}
bool Universe::get_weather(uint64_t id,nautilus_weather_state& out)const noexcept{
    const auto it=directory_.planets().find(id);if(it==directory_.planets().end())return false;
    const auto& p=it->second;out=weather_at(climates_[p.style-NAUTILUS_FOREST],p.seed,id,tick_).state;return true;
}
nautilus_error Universe::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return local_?game().submit_input(walk,steer,flags,action,locked_id):NAUTILUS_DENIED;
}
uint32_t Universe::update(double elapsed_ms){
    if(!local_)return 0;
    const auto steps=game().update(elapsed_ms);tick_+=steps;
    for(auto& [id,live]:scenes_)if(id!=local_->address.scene_id)live->update(steps*20.);
    return steps;
}
std::unique_ptr<Game> Universe::build_scene(SceneAddress address,bool validate_only)const{
    if(!directory_.valid_address(address))return {};
    const auto& s=directory_.scenes().at(address.scene_id);
    const auto& mount=directory_.mounts().at(address.scene_id);
    // 场景类型独立；当前只装配已实现的星球地表规则，不用假星球模拟太空。
    if(s.kind!=SceneKind::surface||!mount.planet_id)return {};
    const auto& p=directory_.planets().at(mount.planet_id);
    const auto generation=s.progress||s.generation!=PlanetGeneration{}?s.generation:generation_defaults_[p.style-NAUTILUS_FOREST];
    auto next=std::make_unique<Game>(Game::SceneInit{},root_,p.seed,p.id,p.style,generation,validate_only?std::shared_ptr<CharacterDomain>{}:domain_);
    if(s.progress){
        auto progress=*s.progress;
        if(progress.saved_tick>tick_)throw std::runtime_error("场景时间超前");
        if(!validate_only){
            const auto elapsed=double(tick_-progress.saved_tick)*.02;
            for(auto& b:progress.bushes)b.ready=std::max(0.,b.ready-elapsed);
            for(auto& ready:progress.resource_ready)ready=std::max(0.,ready-elapsed);
        }
        if(!next->restore_planet(progress))throw std::runtime_error("场景状态恢复失败");
    }
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physical_&&!validate_only)next->enable_planet_physics();
#endif
    next->set_planet_owner(directory_.owner(p.id));
    next->set_climate(climates_.at(p.style-NAUTILUS_FOREST));next->set_time(tick_);
    if(!validate_only&&host_sampler_){next->set_pose_sampler(host_sampler_,host_sampler_user_);next->validate_pose_sampler();}
    return next;
}
bool Universe::activate_scene(SceneAddress address){
    if(!directory_.valid_address(address))return false;
    if(scenes_.contains(address.scene_id))return true;
    auto next=build_scene(address);
    if(!next)return false;
    const auto& record=directory_.scenes().at(address.scene_id);
    const auto planet=directory_.mounts().at(address.scene_id).planet_id;
    const auto generation=record.progress||record.generation!=PlanetGeneration{}?record.generation:generation_defaults_[directory_.planets().at(planet).style-NAUTILUS_FOREST];
    scenes_.emplace(address.scene_id,std::move(next));
    directory_.activate_scene(address.scene_id,generation);
    return true;
}
bool Universe::deactivate_scene(uint64_t id){
    const auto it=scenes_.find(id);if(it==scenes_.end()||it->second->has_players())return false;
    directory_.save_scene(id,it->second->capture_planet(tick_));
    scenes_.erase(it);return true;
}
void Universe::sleep_if_idle(uint64_t id){
    if(directory_.scenes().at(id).activity==SceneActivity::on_demand&&scenes_.contains(id)){
        // 休眠是优化；快照分配失败时保留活动实例及权威数据。
        try{deactivate_scene(id);}catch(...){}
    }
}
bool Universe::set_scene_activity(uint64_t id,SceneActivity activity){
    if(!directory_.scenes().contains(id)||activity>SceneActivity::always)return false;
    if(activity==SceneActivity::always){
        const auto it=directory_.mounts().find(id);
        if(it!=directory_.mounts().end()&&!activate_scene({it->second.universe_id,id}))return false;
    }
    directory_.set_activity(id,activity);
    if(activity==SceneActivity::on_demand)sleep_if_idle(id);
    return true;
}
void Universe::start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user){
    if(!hosting_)throw std::logic_error("本地视图不能作为权威宿主");
    root_=root;host_sampler_=sampler;host_sampler_user_=user;
    // 可选出生场景的动作资源必须在开放连接前验证，无需创建玩家。
    if(sampler)if(const auto address=spawn_address()){
        auto candidate=build_scene(*address,true);
        if(!candidate)throw std::runtime_error("出生场景无法装配");
        candidate->set_pose_sampler(sampler,user);candidate->validate_pose_sampler();
    }
    for(auto& [id,live]:scenes_){live->set_pose_sampler(sampler,user);live->validate_pose_sampler();}
    for(const auto& [id,mount]:directory_.mounts())if(directory_.scenes().at(id).activity==SceneActivity::always)
        ensure(activate_scene({mount.universe_id,id}));
}
CharacterHandle Universe::character_handle(uint64_t id)const{
    for(const auto& [player,binding]:online_)if(binding.character_id==id)return scenes_.at(binding.address.scene_id)->character_handle(binding.session);
    return detached_.at(id);
}
std::optional<CharacterLocation> Universe::character_location(uint64_t id)const{
    for(const auto& [player,binding]:online_)if(binding.character_id==id)
        return CharacterLocation{binding.address,scenes_.at(binding.address.scene_id)->character_pose(binding.session)};
    const auto it=locations_.find(id);return it==locations_.end()?std::nullopt:std::optional<CharacterLocation>{it->second};
}
std::optional<SceneAddress> Universe::spawn_address()const{
    const auto id=directory_.spawn(config_.universe_id);
    if(id)return SceneAddress{config_.universe_id,id};
    for(const auto& [universe,scene]:directory_.spawns())return SceneAddress{universe,scene};
    return {};
}
std::optional<Universe::Binding> Universe::attach_player(uint64_t player,uint64_t character,SceneAddress address){
    const auto handle=detached_.find(character);
    if(!directory_.players().contains(player)||directory_.controller(character)!=player||handle==detached_.end()||online_.contains(player)||!directory_.valid_address(address))return {};
    const auto location=locations_.find(character);
    const auto pose=location!=locations_.end()&&location->second.address==address?std::optional<ScenePose>{location->second.placement}:std::nullopt;
    if(!activate_scene(address))return {};
    // 先准备绑定节点；失败时不撤销独立角色资产。
    auto [entry,inserted]=online_.emplace(player,Binding{address,0,player,character});
    if(!inserted)return {};
    uint64_t session=0;
    try{session=scene(address.scene_id).attach_character(player,handle->second,pose);}
    catch(...){online_.erase(entry);sleep_if_idle(address.scene_id);throw;}
    if(!session){online_.erase(entry);sleep_if_idle(address.scene_id);return {};}
    entry->second.session=session;detached_.erase(handle);locations_.erase(character);
    return entry->second;
}
bool valid_character_key(std::string_view key)noexcept{
    return !key.empty()&&key.size()<=128&&key.size()%2==0&&key.find_first_not_of("0123456789abcdef")==std::string_view::npos;
}
std::optional<Universe::Binding> Universe::connect_player(const std::string& key){
    if(!valid_character_key(key))return {};
    auto player=directory_.player_for(key);
    if(!player){player=next_id(directory_.players());if(!create_player(player,key))return {};}
    if(online_.contains(player))return {};
    auto character=directory_.first_character(player);
    if(!character){character=next_id(directory_.characters());if(!create_character(character)||!assign_character(player,character))return {};}
    const auto last=character_location(character);
    const auto address=last&&directory_.valid_address(last->address)?std::optional<SceneAddress>{last->address}:spawn_address();
    if(!address)return {}; // 没有出生场景也不销毁已创建的独立玩家/角色
    std::optional<Binding> binding;
    try{binding=attach_player(player,character,*address);}catch(const std::runtime_error&){return {};}
    // 出生时自动认领是可选规则，失败不撤销已提交的角色绑定。
    if(binding&&!last&&!directory_.home(player)){
        const auto planet=directory_.mounts().at(address->scene_id).planet_id;
        if(planet&&!directory_.owner(planet))try{claim_planet(player,planet);}catch(const std::exception&){}
    }
    return binding;
}
void Universe::disconnect_player(uint64_t player){
    const auto it=online_.find(player);if(it==online_.end())return;
    const auto binding=it->second;
    const auto handle=character_handle(binding.character_id);
    const auto location=character_location(binding.character_id).value();
    detached_.emplace(binding.character_id,handle);
    try{locations_.insert_or_assign(binding.character_id,location);}
    catch(...){detached_.erase(binding.character_id);throw;}
    if(!scene(binding.address.scene_id).detach_character(binding.session)){
        detached_.erase(binding.character_id);locations_.erase(binding.character_id);
        throw std::logic_error("解绑角色失败");
    }
    online_.erase(it);
    if(local_&&local_->player_id==player)local_.reset();
    sleep_if_idle(binding.address.scene_id);
}
std::optional<Universe::Binding> Universe::move_player(uint64_t player,SceneAddress destination){
    const auto it=online_.find(player);
    if(it==online_.end()||!directory_.valid_address(destination))return {};
    auto& binding=it->second;if(binding.address==destination)return binding;
    const auto previous=binding;
    const auto handle=character_handle(binding.character_id);
    try{if(!activate_scene(destination))return {};}
    catch(const std::runtime_error&){return {};}
    auto& target=scene(destination.scene_id);
    uint64_t session=0;
    try{session=target.attach_character(player,handle);}
    catch(const std::exception&){sleep_if_idle(destination.scene_id);return {};}
    if(!session){sleep_if_idle(destination.scene_id);return {};}
    // 串行提交边界内先准备目标角色壳，源和目标引用同一资产句柄；不复制、不重新发放私人资产。
    if(!scene(previous.address.scene_id).detach_character(previous.session)){
        target.detach_character(session);sleep_if_idle(destination.scene_id);return {};
    }
    binding={destination,session,player,previous.character_id};
    if(local_&&local_->player_id==player){local_=binding;target.bind_local(session);}
    sleep_if_idle(previous.address.scene_id);
    return binding;
}
std::optional<Universe::Binding> Universe::visit_planet(uint64_t player,uint64_t universe,uint64_t planet){
    const auto scene=directory_.landing_scene(universe,planet);
    return scene?move_player(player,{universe,scene}):std::nullopt;
}
bool Universe::step_host(){
    ++tick_;
    for(const auto& [id,mount]:directory_.mounts())if(directory_.scenes().at(id).activity==SceneActivity::always&&!scenes_.contains(id))
        activate_scene({mount.universe_id,id});
    for(auto& [id,instance]:scenes_)instance->update(20);
    return !scenes_.empty();
}
nautilus_error Universe::travel(uint64_t planet,uint32_t action){
    if(!local_||hosting_)return NAUTILUS_DENIED;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    const auto player=local_->player_id,universe=local_->address.universe_id;
    if(!directory_.planets().contains(planet))return NAUTILUS_UNKNOWN_PLANET;
    if(action==NAUTILUS_ABANDON)return abandon_planet(player,planet)?NAUTILUS_OK:NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&directory_.owner(planet)!=player){
        if(!config_.allow_claim||directory_.planets().at(planet).public_access||directory_.owner(planet)||
            (directory_.home(player)&&!config_.allow_relocation))return NAUTILUS_DENIED;
    }
    if(!visit_planet(player,universe,planet))return NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!claim_planet(player,planet))return NAUTILUS_DENIED;
    return NAUTILUS_OK;
}
}
