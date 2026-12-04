#include "nautilus/systems/weapon_system.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <algorithm>
#include <utility>
#include <stdexcept>
namespace nautilus {
void WeaponSystem::load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog){
    const auto docs=YAML::LoadAllFromFile((root/"templates/combat/weapons.yaml").string());
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=2||docs[0]["schema_version"].as<uint32_t>()!=2||!docs[0]["weapons"].IsSequence())
        throw std::runtime_error("武器能力配置格式非法");
    std::vector<WeaponProfile> candidate(catalog.size()+1);
    std::vector<bool> seen(catalog.size()+1);
    for(const auto& row:docs[0]["weapons"]){
        if(!row.IsMap()||row.size()!=2||!row["item_id"]||!row["capabilities"]||!row["capabilities"].IsMap())
            throw std::runtime_error("武器能力字段非法");
        const auto item=row["item_id"].as<std::string>();
        const auto gear=catalog.index(item);
        if(gear<0||seen[gear+1])throw std::runtime_error("武器物品定义未知或重复："+item);
        seen[gear+1]=true;
        auto& p=candidate[gear+1];
        const auto caps=row["capabilities"];
        if(caps.size()==0||caps.size()>2)throw std::runtime_error("武器能力列表为空或过多："+item);
        // 每种能力独立解析；拒绝重复或未知能力，不保留旧版平铺字段。
        for(const auto& entry:caps){
            const auto key=entry.first.as<std::string>();const auto data=entry.second;
            if(key=="attack"){
                if(p.attack||!data.IsMap()||data.size()!=5||!data["moveset"]||!data["range_source"]||!data["range_m"]||!data["draw_s"]||!data["projectile_speed_mps"])
                    throw std::runtime_error("攻击能力字段非法："+item);
                AttackCapability a;
                a.moveset_index=abilities.moveset_id(data["moveset"].as<std::string>());
                if(!a.moveset_index)throw std::runtime_error("未知攻击动作集："+item);
                const auto source=data["range_source"].as<std::string>();
                if(source=="normal")a.range_source=RangeSource::normal;
                else if(source=="sword")a.range_source=RangeSource::sword;
                else if(source=="axe")a.range_source=RangeSource::axe;
                else if(source=="bow")a.range_source=RangeSource::bow;
                else throw std::runtime_error("武器距离来源非法："+item);
                a.range_m=data["range_m"].as<double>();
                a.draw_s=data["draw_s"].as<double>();a.projectile_speed_mps=data["projectile_speed_mps"].as<double>();
                if(!std::isfinite(a.range_m)||a.range_m<0||a.range_m>1000)throw std::runtime_error("武器距离非法："+item);
                if(!std::isfinite(a.draw_s)||a.draw_s<0||a.draw_s>10||(a.draw_s>0&&a.draw_s<.02)||
                   !std::isfinite(a.projectile_speed_mps)||a.projectile_speed_mps<0||a.projectile_speed_mps>1000)
                    throw std::runtime_error("投射物参数非法："+item);
                const auto* moveset=abilities.moveset(a.moveset_index);
                if((a.draw_s>0||a.projectile_speed_mps>0)&&moveset->hit_type!=HitType::projectile)
                    throw std::runtime_error("非投射物动作集不得配置拉弓或箭速："+item);
                p.attack=std::move(a);
            }else if(key=="guard"){
                if(p.guard||!data.IsMap()||data.size()!=2||!data["geometry"]||!data["socket"])
                    throw std::runtime_error("格挡能力字段非法："+item);
                GuardCapability g;
                g.geometry=data["geometry"].as<std::string>();
                const auto socket=data["socket"].as<std::string>();
                if(socket=="weapon")g.socket=GuardSocket::weapon;
                else if(socket=="shield")g.socket=GuardSocket::shield;
                else if(socket=="projectile")g.socket=GuardSocket::projectile;
                else throw std::runtime_error("未知格挡挂点："+item);
                if(g.geometry.empty())throw std::runtime_error("格挡几何为空："+item);
                p.guard=std::move(g);
            }else throw std::runtime_error("未知武器能力："+key);
        }
    }
    double maximum=0;for(const auto& row:candidate)if(row.attack)maximum=std::max(maximum,row.attack->range_m);
    profiles_=std::move(candidate);max_override_=maximum;
}
const WeaponProfile& WeaponSystem::profile(uint32_t gear) const noexcept{return profiles_[gear<profiles_.size()?gear:0];}
double WeaponSystem::range(uint32_t gear,const Config& config,double normal_range) const noexcept{
    const auto& attack=profile(gear).attack;
    if(!attack)return 0.;
    const auto& p=*attack;
    if(p.range_m>0)return p.range_m;
    switch(p.range_source){
        case RangeSource::sword:return config.sword_range_m;
        case RangeSource::axe:return config.axe_range_m;
        case RangeSource::bow:return config.bow_range_m;
        default:return normal_range;
    }
}
double WeaponSystem::max_range(const Config& c,double normal) const noexcept{
    // 配置任意多装备也不在固定步遍历目录；默认射程调参仍即时生效。
    return std::max({normal,c.sword_range_m,c.axe_range_m,c.bow_range_m,max_override_});
}
double WeaponSystem::draw_time(uint32_t gear,const Config& config) const noexcept{
    const auto& p=profile(gear).attack;
    return p&&p->draw_s>0?p->draw_s:config.bow_draw_s;
}
double WeaponSystem::projectile_speed(uint32_t gear,const Config& config) const noexcept{
    const auto& p=profile(gear).attack;
    return p&&p->projectile_speed_mps>0?p->projectile_speed_mps:config.bow_arrow_speed_mps;
}
uint32_t WeaponSystem::guard_gear(uint32_t main,uint32_t off,const AbilitySystem& abilities)const noexcept{
    // 持弓占用副手表现；副手盾不会凭空挡箭。主手自身声明的格挡不受该限制。
    if(!projectile(main,abilities)&&can_guard(off))return off;
    return can_guard(main)?main:0;
}
bool WeaponSystem::projectile(uint32_t gear,const AbilitySystem& abilities) const noexcept{
    const auto* m=abilities.moveset(moveset_index(gear));
    return m&&m->hit_type==HitType::projectile;
}
bool WeaponSystem::gathers(uint32_t gear,const AbilitySystem& abilities) const noexcept{
    const auto* m=abilities.moveset(moveset_index(gear));
    return m&&m->gather;
}
}
