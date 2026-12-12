#include "nautilus/ecs/systems/weapon_system.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <algorithm>
#include <utility>
#include <stdexcept>
#include <fstream>
#include <iterator>
namespace nautilus {
void WeaponSystem::load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog){
    std::ifstream in(root/"templates/combat/weapons.yaml");
    if(!in)throw std::runtime_error("缺少武器能力配置");
    const std::string yaml{std::istreambuf_iterator<char>(in),{}};
    load_yaml(yaml,abilities,catalog);
}
void WeaponSystem::load_yaml(std::string_view yaml,const AbilitySystem& abilities,const GearCatalog& catalog){
    const auto docs=YAML::LoadAll(std::string(yaml));
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=2||docs[0]["schema_version"].as<uint32_t>()!=4||!docs[0]["weapons"].IsSequence())
        throw std::runtime_error("武器能力配置格式非法");
    const auto parse_socket=[](const YAML::Node& node){
        const auto socket=node.as<std::string>();
        if(socket=="weapon")return CombatSocket::weapon;
        if(socket=="shield")return CombatSocket::shield;
        if(socket=="projectile")return CombatSocket::projectile;
        throw std::runtime_error("未知装备挂点："+socket);
    };
    const auto number=[](const YAML::Node& row,const char* key,double lo,double hi){
        const double v=row[key].as<double>();
        if(!std::isfinite(v)||v<lo||v>hi)throw std::runtime_error(std::string("武器能力数值非法：")+key);
        return v;
    };
    const auto clip=[](const YAML::Node& node){
        const auto name=node.as<std::string>();
        if(name.empty()||name.size()>=48)throw std::runtime_error("武器动画名称非法："+name);
        return name;
    };
    std::vector<WeaponProfile> candidate(catalog.size()+2);
    std::vector<bool> seen(catalog.size()+2);
    for(const auto& row:docs[0]["weapons"]){
        if(!row.IsMap()||row.size()!=5||!row["switch_animation"]||!row["item_id"]||!row["capabilities"]||!row["capabilities"].IsMap()||!row["bindings"]||!row["occupies_off_hand"])
            throw std::runtime_error("武器能力字段非法");
        const auto item=row["item_id"].as<std::string>();
        const auto gear=item=="unarmed"?static_cast<int>(catalog.size()):catalog.index(item);
        if(gear<0||seen[gear+1])throw std::runtime_error("武器物品定义未知或重复："+item);
        seen[gear+1]=true;
        auto& p=candidate[gear+1];p.switch_animation=clip(row["switch_animation"]);
        const auto caps=row["capabilities"];
        if(caps.size()>2)throw std::runtime_error("武器能力列表过多："+item);
        // 每种能力独立解析；拒绝重复或未知能力，不保留旧版平铺字段。
        for(const auto& entry:caps){
            const auto key=entry.first.as<std::string>();const auto data=entry.second;
            if(key=="attack"){
                if(p.attack||!data.IsMap()||!data["socket"]||!data["moveset"]||!data["range_m"]||!data["projectile"])
                    throw std::runtime_error("攻击能力字段非法："+item);
                AttackCapability a;a.socket=parse_socket(data["socket"]);
                a.moveset_index=abilities.moveset_id(data["moveset"].as<std::string>());
                if(!a.moveset_index)throw std::runtime_error("未知攻击动作集："+item);
                a.range_m=number(data,"range_m",.001,1000);
                const auto* moveset=abilities.moveset(a.moveset_index);
                const bool projectile=moveset->hit_type==HitType::projectile;
                const bool has_approach=data["approach_distance_m"].IsDefined();
                const bool fists=item=="unarmed";
                if(fists)a.base_attack=static_cast<float>(number(data,"base_attack",0,10000));
                if(data.size()!=4u+has_approach+fists||(projectile&&has_approach))
                    throw std::runtime_error("攻击能力字段非法："+item);
                a.approach_distance_m=has_approach?std::min(a.range_m,number(data,"approach_distance_m",.001,1000)):a.range_m;
                if(projectile!=(a.socket==CombatSocket::projectile)||projectile!=data["projectile"].IsMap())
                    throw std::runtime_error("攻击类型、挂点和投射参数不一致："+item);
                if(projectile){
                    const auto q=data["projectile"];
                    if(q.size()!=10)throw std::runtime_error("投射能力字段非法："+item);
                    ProjectileCapability v;
                    v.draw_s=number(q,"draw_s",.02,10);v.speed_mps=number(q,"speed_mps",.001,1000);
                    v.min_speed_factor=number(q,"min_speed_factor",.001,1);
                    v.min_damage_factor=number(q,"min_damage_factor",0,100);
                    v.max_damage_factor=number(q,"max_damage_factor",v.min_damage_factor,100);
                    v.launch_height_m=number(q,"launch_height_m",0,5);v.embedded_s=number(q,"embedded_s",0,10);
                    v.geometry=q["geometry"].as<std::string>();
                    v.prepare_animation=clip(q["prepare_animation"]);v.aim_animation=clip(q["aim_animation"]);
                    if(v.geometry.empty())throw std::runtime_error("投射挂点几何不能为空："+item);
                    a.projectile=std::move(v);
                }else if(!data["projectile"].IsNull())throw std::runtime_error("非投射攻击必须声明 projectile: null");
                p.attack=std::move(a);
            }else if(key=="guard"){
                if(p.guard||!data.IsMap()||data.size()!=7||!data["geometry"]||!data["socket"]||!data["animation"])
                    throw std::runtime_error("格挡能力字段非法："+item);
                GuardCapability g;
                g.geometry=data["geometry"].as<std::string>();
                g.socket=data["socket"].as<std::string>()=="body"?CombatSocket::body:parse_socket(data["socket"]);g.animation=clip(data["animation"]);
                g.half_angle_deg=number(data,"half_angle_deg",.001,180);
                g.damage_factor=number(data,"damage_factor",0,1);
                g.stamina=number(data,"stamina",0,10000);g.perfect_stamina=number(data,"perfect_stamina",0,g.stamina);
                if(g.geometry.empty())throw std::runtime_error("格挡几何为空："+item);
                p.guard=std::move(g);
            }else throw std::runtime_error("未知武器能力："+key);
        }
        p.occupies_off_hand=row["occupies_off_hand"].as<bool>();
        const auto bindings=row["bindings"];
        if(!bindings.IsMap()||bindings.size()!=2||!bindings["primary"]||!bindings["secondary"])
            throw std::runtime_error("输入通道映射非法："+item);
        bool attack_bound=false,guard_bound=false;
        for(size_t i=0;i<2;++i){
            const auto b=bindings[i==0?"primary":"secondary"];
            if(!b.IsMap()||b.size()!=2||!b["ability"]||!b["priority"])throw std::runtime_error("输入绑定字段非法："+item);
            auto& result=p.bindings[i];const auto kind=b["ability"].as<std::string>();
            result.priority=b["priority"].as<uint32_t>();
            if(kind=="none")result.kind=BindingKind::none;
            else if(kind=="attack"&&p.attack){result.kind=BindingKind::attack;attack_bound=true;}
            else if(kind=="guard"&&p.guard){result.kind=BindingKind::guard;guard_bound=true;}
            else if(kind=="aim"&&p.attack&&abilities.moveset(p.attack->moveset_index)->hit_type==HitType::projectile)result.kind=BindingKind::aim;
            else throw std::runtime_error("输入绑定引用不存在的能力："+item);
            if((result.kind==BindingKind::none)!=(result.priority==0)||result.priority>1000)
                throw std::runtime_error("输入绑定优先级非法："+item);
        }
        if(bool(p.attack)!=attack_bound||bool(p.guard)!=guard_bound)throw std::runtime_error("存在未绑定的武器能力："+item);
    }
    const auto& fists=candidate.back();
    if(!fists.attack||fists.attack->projectile||!fists.guard||fists.attack->socket!=CombatSocket::weapon||
       fists.guard->socket!=CombatSocket::shield||fists.bindings[0].kind!=BindingKind::attack||
       fists.bindings[1].kind!=BindingKind::guard||fists.occupies_off_hand)throw std::runtime_error("徒手能力配置非法");
    double maximum=0;for(const auto& row:candidate)if(row.attack)maximum=std::max(maximum,row.attack->range_m);
    profiles_=std::move(candidate);max_range_=maximum;
}
const WeaponProfile& WeaponSystem::profile(uint32_t gear) const noexcept{return gear==unarmed_gear?profiles_.back():profiles_[gear<profiles_.size()-1?gear:0];}
double WeaponSystem::range(uint32_t gear)const noexcept{
    const auto& a=profile(gear).attack;return a?a->range_m:0.;
}
double WeaponSystem::draw_time(uint32_t gear)const noexcept{
    const auto& a=profile(gear).attack;return a&&a->projectile?a->projectile->draw_s:0.;
}
bool WeaponSystem::same_layout(const WeaponSystem& other)const noexcept{
    if(profiles_.size()!=other.profiles_.size())return false;
    for(size_t i=0;i<profiles_.size();++i){
        const auto& a=profiles_[i];const auto& b=other.profiles_[i];
        if(bool(a.attack)!=bool(b.attack)||bool(a.guard)!=bool(b.guard)||a.occupies_off_hand!=b.occupies_off_hand)return false;
        for(size_t k=0;k<2;++k)if(a.bindings[k].kind!=b.bindings[k].kind)return false;
        if(a.attack&&(a.attack->moveset_index!=b.attack->moveset_index||a.attack->socket!=b.attack->socket||
            bool(a.attack->projectile)!=bool(b.attack->projectile)))return false;
        if(a.guard&&(a.guard->socket!=b.guard->socket||a.guard->geometry!=b.guard->geometry))return false;
        if(a.attack&&a.attack->projectile&&a.attack->projectile->geometry!=b.attack->projectile->geometry)return false;
    }
    return true;
}
ResolvedBinding WeaponSystem::binding(uint32_t main,uint32_t off,InputChannel channel)const noexcept{
    ResolvedBinding selected{};uint32_t priority=0;
    const std::array<uint32_t,2> gears{main,occupies_off_hand(main)?0u:off};
    for(uint32_t slot=0;slot<gears.size();++slot){
        const auto& b=profile(gears[slot]).bindings[static_cast<size_t>(channel)];
        if(b.kind!=BindingKind::none&&b.priority>priority){selected={gears[slot],slot,b.kind};priority=b.priority;}
    }
    if(!main&&!selected.gear){
        const auto& b=profile(unarmed_gear).bindings[static_cast<size_t>(channel)];
        return {unarmed_gear,0,b.kind};
    }
    return selected;
}
bool WeaponSystem::gathers(uint32_t gear,const AbilitySystem& abilities) const noexcept{
    const auto* m=abilities.moveset(moveset_index(gear));
    return m&&m->gather;
}
}
