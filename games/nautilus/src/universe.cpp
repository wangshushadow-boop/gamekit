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
Universe::Universe(HostInit,const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style)
    :root_(root),config_(load_universe_config(root/"templates/universe.yaml")),player_id_(player_id),initial_id_(planet_id),
     home_id_(planet_id),current_id_(planet_id),initial_seed_(seed),initial_style_(style),hosting_(true){
    if(!player_id||!planet_id||style<NAUTILUS_FOREST||style>NAUTILUS_SNOW)throw std::invalid_argument("宇宙身份");
    for(size_t i=0;i<climates_.size();++i)climates_[i]=load_planet_climate(root,static_cast<uint32_t>(i)+NAUTILUS_FOREST);
    generate();
}
Universe::Universe(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit)
    :Universe(HostInit{},root,seed,player_id,planet_id,style){
    hosting_=false;
    scenes_[planet_id]=std::make_unique<Game>(root_,seed,player_id_,planet_id,style);
    if(starter_kit)game().grant_starter_items();
    refresh_weather();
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
            Game candidate(Game::SceneInit{},root_,initial_seed_,initial_id_,initial_style_,next[initial_style_-NAUTILUS_FOREST]);
            for(auto& [id,live]:scenes_)live->apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),true);
            if(!validate_only)for(auto& [id,live]:scenes_)live->apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),false);
        }else{
            const auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            for(auto& defaults:next)defaults.actors=yaml;
            Game candidate(Game::SceneInit{},root_,initial_seed_,initial_id_,initial_style_,next[initial_style_-NAUTILUS_FOREST]);
        }
        if(!validate_only){generation_defaults_=std::move(next);root_=root;}
        return;
    }
    constexpr const char* styles[]={"forest","ocean","desert","snow"};
    for(uint32_t i=0;i<climates_.size();++i){
        if(path=="templates/planet/"+std::string(styles[i])+".yaml"){
            auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            auto next=generation_defaults_[i];next.terrain=yaml;
            Game candidate(Game::SceneInit{},root_,initial_seed_,initial_id_,i+NAUTILUS_FOREST,next);
            if(!validate_only)generation_defaults_[i]=std::move(next);
            return;
        }
        if(path!="templates/climate/"+std::string(styles[i])+".yaml")continue;
        auto next=load_planet_climate(root,i+NAUTILUS_FOREST);
        if(!validate_only){
            for(auto& [id,live]:scenes_)if(find(id)->data.style==i+NAUTILUS_FOREST)live->set_climate(next);
            climates_[i]=std::move(next);root_=root;
        }
        return;
    }
    const auto parent=std::filesystem::path(path).parent_path();
    if(parent=="templates/character"||parent=="templates/inventory"||parent=="templates/equipment"){
        // 检查已访问星球的库存/角色约束。现有 Game 的瞬时战斗状态继续由原实例持有。
        auto persisted=save();
        try{Universe::restore(root,persisted,hosting_);}
        catch(const std::runtime_error&){throw std::runtime_error("此修改与现有存档中的物品、属性或容量不相容");}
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
void Universe::generate(){
    planets_.push_back({{initial_id_,player_id_,0,0,0,initial_style_,initial_seed_,NAUTILUS_PRIVATE,0},{}});
    const auto radius=static_cast<int64_t>(config_.sector_radius),side=config_.sector_size,half=side/2;
    // 每区块 2×2×2 子格；中心抖动上限保证跨区块最小间距，并避开原点家园。
    const auto jitter=std::min((half-config_.min_planet_distance)/2,side/4-config_.min_planet_distance);
    uint64_t next_id=1ULL<<40;
    uint32_t weight=0;for(auto w:config_.planet_weights)weight+=w;
    for(int64_t z=-radius;z<=radius;++z)for(int64_t y=-radius;y<=radius;++y)for(int64_t x=-radius;x<=radius;++x){
        std::mt19937_64 rng(mix(config_.seed^mix(static_cast<uint64_t>(x))^mix(static_cast<uint64_t>(y)+0x2311)^mix(static_cast<uint64_t>(z)+0x9812)));
        const uint32_t count=config_.min_planets_per_sector+static_cast<uint32_t>(rng()%(config_.max_planets_per_sector-config_.min_planets_per_sector+1));
        std::array<uint32_t,8> cells{0,1,2,3,4,5,6,7};
        for(size_t i=cells.size()-1;i>0;--i)std::swap(cells[i],cells[rng()%(i+1)]);
        auto offset=[&](uint32_t bit){return side/4+int64_t(bit)*half+static_cast<int64_t>(rng()%(2*jitter+1))-jitter;};
        for(uint32_t i=0;i<count;++i){
            if(next_id==initial_id_)++next_id;
            const auto cell=cells[i];auto pick=rng()%weight;uint32_t style=1;
            while(pick>=config_.planet_weights[style-1]){pick-=config_.planet_weights[style-1];++style;}
            nautilus_planet_record row{next_id++,0,x*side+offset(cell&1),y*side+offset((cell>>1)&1),z*side+offset((cell>>2)&1),
                style,static_cast<uint32_t>(rng()),NAUTILUS_UNCLAIMED,0};
            // 原点区块的一颗系统公共星球不可认领。
            if(x==0&&y==0&&z==0&&i==0)row.status=NAUTILUS_PUBLIC;
            planets_.push_back({row,{}});
        }
    }
}
PlanetEntry* Universe::find(uint64_t id)noexcept{
    for(auto& e:planets_)if(e.data.planet_id==id)return &e;return nullptr;
}
const PlanetEntry* Universe::find(uint64_t id)const noexcept{
    for(const auto& e:planets_)if(e.data.planet_id==id)return &e;return nullptr;
}
nautilus_universe_state Universe::state()const noexcept{return {player_id_,home_id_,current_id_,tick_,static_cast<uint32_t>(planets_.size()),0};}
bool Universe::get_weather(uint64_t id,nautilus_weather_state& out)const noexcept{
    const auto* e=find(id);if(!e)return false;out=weather_at(climates_[e->data.style-NAUTILUS_FOREST],e->data.seed,id,tick_).state;return true;
}
void Universe::refresh_weather()noexcept{
    game().set_time(tick_);
}
nautilus_error Universe::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return game().submit_input(walk,steer,flags,action,locked_id);
}
uint32_t Universe::update(double elapsed_ms){
    const auto steps=game().update(elapsed_ms);tick_+=steps;return steps;
}
std::unique_ptr<Game> Universe::activate(const PlanetEntry& e,const PlanetProgress* saved)const{
    auto next=std::make_unique<Game>(Game::SceneInit{},root_,e.data.seed,e.data.planet_id,e.data.style,saved?e.generation:generation_defaults_[e.data.style-NAUTILUS_FOREST]);
    auto progress=saved?*saved:next->capture_planet(tick_);
    if(progress.saved_tick>tick_)throw std::runtime_error("星球时间超前");
    // 休眠生态使用基础速度恢复，气候/昼夜按全局时间计算；不补算动物/战斗。
    const double elapsed=double(tick_-progress.saved_tick)*.02;
    for(auto& b:progress.bushes)b.ready=std::max(0.,b.ready-elapsed);
    for(auto& ready:progress.resource_ready)ready=std::max(0.,ready-elapsed);
    if(saved&&!next->restore_planet(progress))throw std::runtime_error("星球状态恢复失败");
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physical_)next->enable_planet_physics();
#endif
    next->set_planet_owner(e.data.owner_id);
    next->set_climate(climates_.at(e.data.style-NAUTILUS_FOREST));
    next->set_time(tick_);
    return next;
}
void Universe::start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user){
    if(!hosting_)throw std::logic_error("本地视图不能作为权威宿主");
    root_=root;
    host_sampler_=sampler;
    host_sampler_user_=user;
    // 资源验证使用不带玩家的场景；无人在线时不创建玩家角色。
    const auto* entry=find(initial_id_);
    auto candidate=activate(*entry,entry->progress?&*entry->progress:nullptr);
    candidate->set_pose_sampler(sampler,user);
    candidate->validate_pose_sampler();
}

PlayerData Universe::player_data(Binding binding)const{
    auto data=scenes_.at(binding.address.scene_id)->capture_member(binding.session);
    for(const auto& entry:planets_)if(entry.data.owner_id==binding.player_id){data.home_planet_id=entry.data.planet_id;break;}
    return data;
}

void Universe::sleep_if_empty(uint64_t id){
    for(const auto& [player,binding]:online_)if(binding.address.scene_id==id)return;
    auto* entry=find(id);
    entry->progress=scenes_.at(id)->capture_planet(tick_);
    scenes_.erase(id);
}

std::optional<Universe::Binding> Universe::enter(uint64_t player,uint64_t id,const PlayerData* saved){
    auto* entry=find(id);
    if(!entry)return {};
    if(auto live=scenes_.find(id);live!=scenes_.end()){
        const auto session=saved?live->second->arrive_player(*saved):live->second->join_player(player);
        if(!session)return {};
        return Binding{{universe_id(),id},session,player};
    }
    const auto& generation=entry->progress?entry->generation:generation_defaults_[entry->data.style-NAUTILUS_FOREST];
    auto next=activate(*entry,entry->progress?&*entry->progress:nullptr);
    next->set_pose_sampler(host_sampler_,host_sampler_user_);
    if(host_sampler_)next->validate_pose_sampler();
    const auto session=saved?next->arrive_player(*saved):next->join_player(player);
    if(!session)return {};
    if(!entry->progress)entry->generation=generation;
    scenes_.emplace(id,std::move(next));
    entry->progress.reset();
    return Binding{{universe_id(),id},session,player};
}

bool valid_character_key(std::string_view key) noexcept{
    // 登录键是角色名 UTF-8 字节的小写十六进制编码。
    return !key.empty() && key.size()<=128 && key.size()%2==0 &&
           key.find_first_not_of("0123456789abcdef")==std::string_view::npos;
}

std::optional<Universe::Binding> Universe::connect_player(const std::string& login_key,bool may_bind_founder){
    if(!valid_character_key(login_key))return {};
    const auto character=characters_.find(login_key);
    uint64_t player=player_id_;
    if(character!=characters_.end())player=character->second;
    else if(!may_bind_founder || std::ranges::any_of(characters_,[this](const auto& row){return row.second==player_id_;})){
        // 分配新角色编号时跳过已有的在线和离线角色。
        player=2;
        while(player==player_id_||offline_.contains(player)||online_.contains(player))++player;
    }
    if(online_.contains(player))return {};
    const auto it=offline_.find(player);
    const PlayerData* saved=it==offline_.end()?nullptr:&it->second;
    std::optional<Binding> binding;
    try { binding=enter(player,saved?saved->current_planet_id:initial_id_,saved); }
    catch(const std::runtime_error&) { return {}; }
    if(binding){
        online_.emplace(player,*binding);
        offline_.erase(player);
        if(character==characters_.end())characters_.emplace(login_key,player);
    }
    return binding;
}

void Universe::disconnect_player(uint64_t player){
    const auto binding=online_.at(player);
    offline_.insert_or_assign(player,player_data(binding));
    scene(binding.address.scene_id).leave_player(binding.session);
    online_.erase(player);
    sleep_if_empty(binding.address.scene_id);
}

std::optional<Universe::Binding> Universe::move_player(uint64_t player,SceneAddress destination){
    if(destination.universe_id!=universe_id())return {};
    auto& binding=online_.at(player);
    if(binding.address==destination)return binding;
    // 准备目的地成功之后才撤销来源场景里的角色会话。
    const auto data=player_data(binding);
    std::optional<Binding> next;
    try { next=enter(player,destination.scene_id,&data); }
    catch(const std::runtime_error&) { return {}; }
    if(!next)return {};
    const auto previous=binding;
    binding=*next;
    scene(previous.address.scene_id).leave_player(previous.session);
    sleep_if_empty(previous.address.scene_id);
    return binding;
}

void Universe::step_host(){
    ++tick_;
    for(auto& [id,instance]:scenes_)instance->update(20);
}

nautilus_error Universe::travel(uint64_t id,uint32_t action){
    if(hosting_)return NAUTILUS_DENIED; // 联机旅行只接受绑定会话的 move_player
    auto* target=find(id);if(!target)return NAUTILUS_UNKNOWN_PLANET;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    if(action==NAUTILUS_ABANDON){
        if(!config_.allow_abandon||home_id_!=id||target->data.owner_id!=player_id_)return NAUTILUS_DENIED;
        target->data.owner_id=0;target->data.status=NAUTILUS_ABANDONED;home_id_=0;game().set_home_access(at_home());game().pause();return NAUTILUS_OK;
    }
    const bool claim=action==NAUTILUS_RELOCATE&&id!=home_id_;
    if(claim&&(!config_.allow_claim||(home_id_&&!config_.allow_relocation)||
        (target->data.status!=NAUTILUS_UNCLAIMED&&target->data.status!=NAUTILUS_ABANDONED)))return NAUTILUS_DENIED;
    // 先完整准备候选会话与离开星球的数据。失败前不修改所有权或玩家。
    if(id!=current_id_){
        const auto player=game().capture_player();
        const auto binding=enter(player_id_,id,&player);
        if(!binding)return NAUTILUS_DENIED;
        const auto source=current_id_;
        game().leave_player(game().primary_session());
        sleep_if_empty(source);
        current_id_=id;
        game().bind_local(binding->session);
    }else game().pause();
    if(claim){
        if(auto* old=find(home_id_)){old->data.owner_id=0;old->data.status=NAUTILUS_ABANDONED;}
        target->data.owner_id=player_id_;target->data.status=NAUTILUS_PRIVATE;home_id_=id;
    }
    game().set_home_access(at_home());
    refresh_weather();return NAUTILUS_OK;
}
}
