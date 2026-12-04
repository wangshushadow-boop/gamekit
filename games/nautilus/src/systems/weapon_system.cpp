#include "nautilus/systems/weapon_system.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <algorithm>
#include <utility>
#include <stdexcept>
namespace nautilus {
void WeaponSystem::load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog){
    const auto docs=YAML::LoadAllFromFile((root/"templates/combat/weapons.yaml").string());
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=2||docs[0]["schema_version"].as<uint32_t>()!=1||!docs[0]["weapons"].IsSequence())
        throw std::runtime_error("武器能力配置格式非法");
    std::vector<WeaponProfile> candidate(catalog.size()+1);
    std::vector<bool> seen(catalog.size()+1);
    for(const auto& row:docs[0]["weapons"]){
        if(!row.IsMap()||row.size()!=7||!row["item_id"]||!row["moveset"]||!row["range_source"]||!row["range_m"]||!row["guard"]||!row["draw_s"]||!row["projectile_speed_mps"])
            throw std::runtime_error("武器能力字段非法");
        const auto item=row["item_id"].as<std::string>();
        const auto gear=catalog.index(item);
        if(gear<0||seen[gear+1])throw std::runtime_error("武器物品定义未知或重复："+item);
        seen[gear+1]=true;
        auto& p=candidate[gear+1];
        const auto set=row["moveset"].as<std::string>();
        p.moveset_index=abilities.moveset_id(set);
        p.guard=row["guard"].as<bool>();
        if((!set.empty()&&!p.moveset_index)||(!p.moveset_index&&!p.guard)||(p.moveset_index&&p.guard))
            throw std::runtime_error("武器动作集或防御能力非法："+item);
        const auto source=row["range_source"].as<std::string>();
        if(source=="normal")p.range_source=RangeSource::normal;
        else if(source=="sword")p.range_source=RangeSource::sword;
        else if(source=="axe")p.range_source=RangeSource::axe;
        else if(source=="bow")p.range_source=RangeSource::bow;
        else throw std::runtime_error("武器距离来源非法："+item);
        p.range_m=row["range_m"].as<double>();
        p.draw_s=row["draw_s"].as<double>();p.projectile_speed_mps=row["projectile_speed_mps"].as<double>();
        if(!std::isfinite(p.range_m)||p.range_m<0||p.range_m>1000)throw std::runtime_error("武器距离非法："+item);
        if(!std::isfinite(p.draw_s)||p.draw_s<0||p.draw_s>10||(p.draw_s>0&&p.draw_s<.02)||
           !std::isfinite(p.projectile_speed_mps)||p.projectile_speed_mps<0||p.projectile_speed_mps>1000)
            throw std::runtime_error("投射物参数非法："+item);
        const auto* moveset=abilities.moveset(p.moveset_index);
        if((p.draw_s>0||p.projectile_speed_mps>0)&&(!moveset||moveset->hit_type!=HitType::projectile))
            throw std::runtime_error("非投射物动作集不得配置拉弓或箭速："+item);
    }
    double maximum=0;for(const auto& row:candidate)maximum=std::max(maximum,row.range_m);
    profiles_=std::move(candidate);max_override_=maximum;
}
const WeaponProfile& WeaponSystem::profile(uint32_t gear) const noexcept{return profiles_[gear<profiles_.size()?gear:0];}
double WeaponSystem::range(uint32_t gear,const Config& config,double normal_range) const noexcept{
    const auto& p=profile(gear);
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
    const auto& p=profile(gear);
    return p.draw_s>0?p.draw_s:config.bow_draw_s;
}
double WeaponSystem::projectile_speed(uint32_t gear,const Config& config) const noexcept{
    const auto& p=profile(gear);
    return p.projectile_speed_mps>0?p.projectile_speed_mps:config.bow_arrow_speed_mps;
}
bool WeaponSystem::projectile(uint32_t gear,const AbilitySystem& abilities) const noexcept{
    const auto* m=abilities.moveset(profile(gear).moveset_index);
    return m&&m->hit_type==HitType::projectile;
}
bool WeaponSystem::gathers(uint32_t gear,const AbilitySystem& abilities) const noexcept{
    const auto* m=abilities.moveset(profile(gear).moveset_index);
    return m&&m->gather;
}
}
