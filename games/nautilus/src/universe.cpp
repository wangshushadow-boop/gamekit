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
    keys(n,{"schema_version","generator_version","seed","sector_size","min_planet_distance","sector_radius","min_planets_per_sector","max_planets_per_sector","planet_weights","ownership"});
    bounded(n["schema_version"],1,1);bounded(n["generator_version"],1,1);
    UniverseConfig c{};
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
Universe::Universe(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style)
    :root_(root),config_(load_universe_config(root/"templates/universe.yaml")),player_id_(player_id),initial_id_(planet_id),
     home_id_(planet_id),current_id_(planet_id),initial_seed_(seed),initial_style_(style){
    if(!player_id||!planet_id||style>NAUTILUS_SNOW)throw std::invalid_argument("宇宙身份");
    constexpr const char* names[]={"legacy","forest","ocean","desert","snow"};
    for(size_t i=0;i<climates_.size();++i)climates_[i]=load_climate(root/"templates/climate"/(std::string(names[i])+".yaml"));
    generate();
    active_=std::make_unique<Game>(root_,seed,player_id_,planet_id,style);refresh_weather();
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
    const auto* e=find(id);if(!e)return false;out=weather_at(climates_[e->data.style],e->data.seed,id,tick_).state;return true;
}
void Universe::refresh_weather()noexcept{
    const auto& e=*find(current_id_);active_->set_environment(weather_at(climates_[e.data.style],e.data.seed,current_id_,tick_));
}
void Universe::adopt(std::unique_ptr<Game> game){active_=std::move(game);refresh_weather();}
nautilus_error Universe::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action){
    // 非家园星球可访问、采集、交易；不能种植、建造或拆除他人遗留建筑。
    if(current_id_!=home_id_&&(action==NAUTILUS_PLANT||action==NAUTILUS_PLACE_BENCH||action==NAUTILUS_PLACE_CABIN||action==NAUTILUS_REMOVE_BUILDING)){
        const auto e=active_->submit_input(walk,steer,flags,0);if(e==NAUTILUS_OK)active_->deny_action();return e;
    }
    return active_->submit_input(walk,steer,flags,action);
}
uint32_t Universe::update(double elapsed_ms){
    refresh_weather();
    const auto steps=active_->update(elapsed_ms);tick_+=steps;refresh_weather();return steps;
}
std::unique_ptr<Game> Universe::activate(const PlanetEntry& e,const PlayerData& player,const PlanetProgress* saved)const{
    auto next=std::make_unique<Game>(root_,e.data.seed,player_id_,e.data.planet_id,e.data.style);
    auto progress=saved?*saved:next->capture_planet(tick_);
    if(progress.saved_tick>tick_)throw std::runtime_error("星球时间超前");
    // 休眠生态使用基础速度恢复，气候/昼夜按全局时间计算；不补算动物/战斗。
    const double elapsed=double(tick_-progress.saved_tick)*.02;
    for(auto& b:progress.bushes)b.ready=std::max(0.,b.ready-elapsed);
    for(auto& ready:progress.resource_ready)ready=std::max(0.,ready-elapsed);
    if(!next->restore_split(player,progress))throw std::runtime_error("星球状态恢复失败");
    next->set_environment(weather_at(climates_[e.data.style],e.data.seed,e.data.planet_id,tick_));
    return next;
}
nautilus_error Universe::travel(uint64_t id,uint32_t action){
    auto* target=find(id);if(!target)return NAUTILUS_UNKNOWN_PLANET;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    if(action==NAUTILUS_ABANDON){
        if(!config_.allow_abandon||home_id_!=id||target->data.owner_id!=player_id_)return NAUTILUS_DENIED;
        target->data.owner_id=0;target->data.status=NAUTILUS_ABANDONED;home_id_=0;active_->pause();return NAUTILUS_OK;
    }
    if(action==NAUTILUS_VISIT&&target->data.status==NAUTILUS_PRIVATE&&target->data.owner_id!=player_id_)return NAUTILUS_DENIED;
    const bool claim=action==NAUTILUS_RELOCATE&&id!=home_id_;
    if(claim&&(!config_.allow_claim||(home_id_&&!config_.allow_relocation)||
        (target->data.status!=NAUTILUS_UNCLAIMED&&target->data.status!=NAUTILUS_ABANDONED)))return NAUTILUS_DENIED;
    // 先完整准备候选会话与离开星球的数据。失败前不修改所有权或玩家。
    if(id!=current_id_){
        auto progress=active_->capture_planet(tick_);
        auto player=active_->capture_player();player.current_planet_id=id;player.p={0,1,0};player.f={0,0,-1};
        auto next=activate(*target,player,target->progress?&*target->progress:nullptr);
        auto* source=find(current_id_);source->progress=std::move(progress);
        target->progress.reset();active_=std::move(next);current_id_=id;
    }else active_->pause();
    if(claim){
        if(auto* old=find(home_id_)){old->data.owner_id=0;old->data.status=NAUTILUS_ABANDONED;}
        target->data.owner_id=player_id_;target->data.status=NAUTILUS_PRIVATE;home_id_=id;
    }
    refresh_weather();return NAUTILUS_OK;
}
}
