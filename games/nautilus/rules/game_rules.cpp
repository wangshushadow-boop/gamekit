#include "nautilus/rules/config_document.hpp"
#include "nautilus/rules/game_rules.hpp"
#include "nautilus/business/simulation/characters.hpp"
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
    const auto n=load_section(path,"world.universe");
    keys(n,{"generator_version","universe_id","seed","sector_size","min_planet_distance","sector_radius","min_planets_per_sector","max_planets_per_sector","home_type_id"});
    bounded(n["generator_version"],1,1);
    UniverseConfig c{};
    c.universe_id=bounded(n["universe_id"],1,9007199254740991ULL);
    c.seed=bounded(n["seed"],0,UINT64_MAX);c.sector_size=static_cast<int64_t>(bounded(n["sector_size"],400,1000000));
    c.min_planet_distance=static_cast<int64_t>(bounded(n["min_planet_distance"],1,c.sector_size/4));
    if(c.sector_size%4)throw std::runtime_error("区块边长必须为四的倍数");
    c.sector_radius=static_cast<uint32_t>(bounded(n["sector_radius"],1,2));
    c.min_planets_per_sector=static_cast<uint32_t>(bounded(n["min_planets_per_sector"],1,8));
    c.max_planets_per_sector=static_cast<uint32_t>(bounded(n["max_planets_per_sector"],c.min_planets_per_sector,8));
    c.types=load_planet_types(path);
    c.home_type_id=static_cast<uint32_t>(bounded(n["home_type_id"],1,UINT32_MAX));
    if(!c.types.contains(c.home_type_id))throw std::runtime_error("家园引用未知星球类型");
    const auto layout=load_section(path,"activities.instance");
    keys(layout,{"line_capacity","public_lines","space_count","interior_count","dungeon_count","boss_delay_ticks","boss_phase_ticks","minimum_credit","casino_fee"});
    c.boss_delay_ticks=bounded(layout["boss_delay_ticks"],0,UINT32_MAX);
    c.boss_phase_ticks=bounded(layout["boss_phase_ticks"],1,UINT32_MAX);
    c.minimum_credit=bounded(layout["minimum_credit"],1,UINT32_MAX);
    c.casino_fee=bounded(layout["casino_fee"],0,UINT32_MAX);
    c.line_capacity=bounded(layout["line_capacity"],1,4096);
    c.public_lines=bounded(layout["public_lines"],1,32);
    c.space_count=bounded(layout["space_count"],0,32);
    c.interior_count=bounded(layout["interior_count"],0,32);
    c.dungeon_count=bounded(layout["dungeon_count"],0,32);
    const auto o=load_section(path,"community.territory");keys(o,{"police_delay_ticks","police_count","police_level","police_strength","purchase_price","declaration_wait_ticks","max_owned_planets","allow_claim","allow_relocation","allow_abandon","allow_transfer"});
    c.police_delay_ticks=static_cast<uint32_t>(bounded(o["police_delay_ticks"],1,UINT32_MAX));
    c.police_count=static_cast<uint32_t>(bounded(o["police_count"],1,64));
    c.police_level=static_cast<uint32_t>(bounded(o["police_level"],1,100));
    c.police_strength=static_cast<uint32_t>(bounded(o["police_strength"],1,100));
    c.purchase_price=bounded(o["purchase_price"],1,9007199254740991ULL);
    c.declaration_wait_ticks=bounded(o["declaration_wait_ticks"],0,UINT32_MAX);
    c.max_owned_planets=static_cast<uint32_t>(bounded(o["max_owned_planets"],1,1024));
    c.allow_claim=o["allow_claim"].as<bool>();c.allow_relocation=o["allow_relocation"].as<bool>();
    c.allow_abandon=o["allow_abandon"].as<bool>();c.allow_transfer=o["allow_transfer"].as<bool>();
    const auto life=load_section(path,"runtime.actor");
    keys(life,{"create_character_on_login","auto_claim_spawn","on_disconnect","allow_cross_universe","control_access"});
    c.create_character_on_login=life["create_character_on_login"].as<bool>();
    c.auto_claim_spawn=life["auto_claim_spawn"].as<bool>();
    c.allow_cross_universe=life["allow_cross_universe"].as<bool>();
    const auto disconnect=life["on_disconnect"].as<std::string>();
    if(disconnect=="despawn")c.on_disconnect=DisconnectPolicy::despawn;
    else if(disconnect=="keep")c.on_disconnect=DisconnectPolicy::keep;
    else if(disconnect=="ai")c.on_disconnect=DisconnectPolicy::ai;
    else throw std::runtime_error("离线规则无效");
    const auto control=life["control_access"].as<std::string>();
    if(control=="owned")c.control_access=ControlAccess::owned;
    else if(control=="any")c.control_access=ControlAccess::any;
    else throw std::runtime_error("角色控制权限规则无效");
    return c;
}
namespace {
template<class Map> uint64_t next_id(const Map& values,uint64_t first=1){
    while(values.contains(first)&&first<9007199254740991ULL)++first;
    if(values.contains(first)||!first||first>9007199254740991ULL)throw std::overflow_error("实体编号耗尽");
    return first;
}
void ensure(bool ok){if(!ok)throw std::runtime_error("世界生成关系失败");}
}
bool valid_character_key(std::string_view key)noexcept{
    return key.size()==64&&key.find_first_not_of("0123456789abcdef")==std::string_view::npos;
}
bool GameRules::can_place_planet(const WorldDirectory& directory,uint64_t planet,PlanetPlacement at)const{
    for(const auto& [id,p]:directory.placements())if(id!=planet&&p.universe_id==at.universe_id&&
        std::hypot(double(p.x)-double(at.x),double(p.y)-double(at.y),double(p.z)-double(at.z))<config_.min_planet_distance)return false;
    return true;
}
bool GameRules::can_control(const WorldDirectory& directory,uint64_t player,uint64_t character)const noexcept{
    return business::simulation::characters::can_control(directory,config_.control_access,player,character);
}
uint64_t GameRules::choose_character(const WorldDirectory& directory,uint64_t player)const noexcept{
    return business::simulation::characters::choose_character(directory,player);
}
std::optional<InstanceAddress> GameRules::choose_spawn(const WorldDirectory& directory,const std::optional<CharacterLocation>& last)const{
    if(last&&directory.valid_address(last->address))return last->address;
    if(const auto scene=directory.spawn(config_.universe_id))return InstanceAddress{config_.universe_id,scene};
    for(const auto& [universe,scene]:directory.spawns())return InstanceAddress{universe,scene};
    return {};
}
std::optional<uint64_t> GameRules::plan_claim(const WorldDirectory& directory,uint64_t player,uint64_t planet)const{
    const auto it=directory.planets().find(planet);
    if(!config_.allow_claim||!player||!directory.players().contains(player)||it==directory.planets().end()||it->second.public_access)return {};
    const auto owner=directory.owner(planet);
    if(owner==player)return uint64_t{0};
    if(owner)return {};
    // 初次分配与主动迁居只占一个家园名额。增持星球必须走付费购买。
    const auto home=directory.home(player);
    if(home)return config_.allow_relocation?std::optional<uint64_t>{home}:std::nullopt;
    return directory.owned_count(player)==0?std::optional<uint64_t>{0}:std::nullopt;
}
bool GameRules::can_abandon(const WorldDirectory& directory,uint64_t player,uint64_t planet)const noexcept{
    return config_.allow_abandon&&player&&directory.owner(planet)==player;
}
bool GameRules::can_transfer(const WorldDirectory& directory,uint64_t planet,uint64_t from,uint64_t to)const noexcept{
    return config_.allow_transfer&&from&&to&&from!=to&&directory.owner(planet)==from&&directory.players().contains(to)&&
        directory.owned_count(to)<config_.max_owned_planets;
}
bool GameRules::can_travel(const WorldDirectory& directory,InstanceAddress from,InstanceAddress to)const noexcept{
    return directory.valid_address(to)&&(from.universe_id==to.universe_id||config_.allow_cross_universe);
}
void GameRules::populate(WorldDirectory& directory,uint64_t universe)const{
    const auto radius=static_cast<int64_t>(config_.sector_radius),side=config_.sector_size,half=side/2;
    const auto jitter=std::min((half-config_.min_planet_distance)/2,side/4-config_.min_planet_distance);
    uint64_t candidate=1ULL<<40;
    // 有序表按稳定 ID 累加，重排定义文件不会改变任意区块的抽样结果。
    uint64_t weight=0;
    for(const auto& [id,type]:config_.types)weight+=type.weight;
    if(!weight)throw std::logic_error("星球生成权重为空");
    const auto seed=directory.universes().at(universe).seed;
    auto provision=[&](SceneKind kind,uint64_t planet,uint32_t count,bool multiple){
        if(!count)return;
        const auto definition=next_id(directory.definitions());
        ensure(directory.add(SceneDefinition{definition,kind,multiple}));
        for(uint32_t index=0;index<count;++index){
            auto instance=next_id(directory.instances());
            InstanceRecord row{instance,definition,{}};
            if(kind==SceneKind::surface)row.data=SurfaceInstanceData{};
            ensure(directory.add(std::move(row)));
            ensure(directory.mount(instance,{universe,planet}));
        }
    };
    provision(SceneKind::space,0,config_.space_count,true);
    provision(SceneKind::dungeon,0,config_.dungeon_count,true);
    for(int64_t z=-radius;z<=radius;++z)for(int64_t y=-radius;y<=radius;++y)for(int64_t x=-radius;x<=radius;++x){
        std::mt19937_64 rng(mix(seed^mix(static_cast<uint64_t>(x))^mix(static_cast<uint64_t>(y)+0x2311)^mix(static_cast<uint64_t>(z)+0x9812)));
        const uint32_t count=config_.min_planets_per_sector+static_cast<uint32_t>(rng()%(config_.max_planets_per_sector-config_.min_planets_per_sector+1));
        std::array<uint32_t,8> cells{0,1,2,3,4,5,6,7};
        for(size_t i=cells.size()-1;i>0;--i)std::swap(cells[i],cells[rng()%(i+1)]);
        auto offset=[&](uint32_t bit){return side/4+int64_t(bit)*half+static_cast<int64_t>(rng()%(2*jitter+1))-jitter;};
        for(uint32_t i=0;i<count;++i){
            const auto id=next_id(directory.planets(),candidate);candidate=id+1;
            const auto cell=cells[i];
            auto pick=rng()%weight;
            auto type=config_.types.begin();
            while(pick>=type->second.weight){pick-=type->second.weight;++type;}
            const auto px=x*side+offset(cell&1),py=y*side+offset((cell>>1)&1),pz=z*side+offset((cell>>2)&1);
            ensure(directory.add(PlanetRecord{id,static_cast<uint32_t>(rng()),type->first,x==0&&y==0&&z==0&&i==0}));
            ensure(directory.place_planet(id,{universe,px,py,pz}));
            const bool shared=directory.planets().at(id).public_access;
            provision(SceneKind::surface,id,shared?config_.public_lines:1,shared);
            if(shared)provision(SceneKind::interior,id,config_.interior_count,true);
        }
    }
}
}
