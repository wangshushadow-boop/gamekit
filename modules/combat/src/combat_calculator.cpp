#include "gamekit/combat/combat_calculator.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace gamekit::combat {
namespace {
bool nonnegative(float v) noexcept {return std::isfinite(v)&&v>=0;}
bool probability(float v) noexcept {return nonnegative(v)&&v<=1;}
bool roll(float v) noexcept {return probability(v)&&v<1;}
bool angle(float v) noexcept {return nonnegative(v)&&v<=180;}
bool fits(double v) noexcept {return std::isfinite(v)&&v>=0&&v<=std::numeric_limits<float>::max();}
bool valid_hit(const HitInput& i) noexcept {
    if(!roll(i.hit_roll))return false;
    if(i.mode==COMBAT_HIT_EXTERNAL)return i.external_hit<=1;
    return i.mode==COMBAT_HIT_GEOMETRY&&nonnegative(i.distance_m)&&angle(i.angle_deg);
}
bool valid_damage(const DamageInput& i) noexcept {return nonnegative(i.attack)&&roll(i.critical_roll);}
bool valid_defense(const DefenseInput& i) noexcept {
    return nonnegative(i.defense)&&probability(i.resistance)&&probability(i.block_rate)&&
        probability(i.block_damage_multiplier)&&roll(i.block_roll);
}
std::uint32_t hit_value(const Rule& r,const HitInput& i) noexcept {
    if(!(r.stages&COMBAT_CHECK_HIT))return 1;
    const bool geometric=i.mode==COMBAT_HIT_EXTERNAL?i.external_hit!=0:
        i.distance_m<=r.range_m&&i.angle_deg<=r.half_angle_deg;
    return geometric&&i.hit_roll<r.hit_probability?1u:0u;
}
Error damage_value(const Rule& r,const DamageInput& i,DamageResult& out) noexcept {
    const bool critical=(r.stages&COMBAT_CRITICAL)&&i.critical_roll<r.critical_rate;
    const double raw=double(i.attack)*((r.stages&COMBAT_SCALE_DAMAGE)?r.damage_multiplier:1.)*(critical?r.critical_multiplier:1.0);
    if(!fits(raw))return COMBAT_OVERFLOW;
    out={static_cast<float>(raw),critical?1u:0u};
    return COMBAT_OK;
}
void defense_value(const Rule& r,float raw,const DefenseInput& i,DefenseResult& out) noexcept {
    double damage=raw;
    bool blocked=false;
    for(auto stage:r.mitigation){
        if(!stage)break;
        switch(stage){
        case COMBAT_ARMOR:
            damage=r.defense_rule==COMBAT_ATTACK_MINUS_DEFENSE?
                std::max(0.,damage-i.defense):damage*r.armor_scale/(double(r.armor_scale)+i.defense);
            break;
        case COMBAT_RESISTANCE:
            damage*=1.-i.resistance;
            break;
        case COMBAT_BLOCK:
            blocked=damage>0&&i.block_roll<i.block_rate;
            if(blocked)damage*=i.block_damage_multiplier;
            break;
        }
    }
    const auto final=static_cast<float>(std::clamp(damage,0.0,double(raw)));
    out={final,raw-final,blocked?1u:0u};
}
Error resolve_valid_rule(const Rule& r,const AttackInput& i,AttackResult& out) noexcept {
    AttackResult result{};
    if(!valid_hit(i.hit)||!valid_damage(i.damage)||!valid_defense(i.defense)) {
        result.error=COMBAT_INVALID_ARGUMENT;out=result;return result.error;
    }
    result.hit=hit_value(r,i.hit);
    if(result.hit) {
        DamageResult damage{};
        auto e=damage_value(r,i.damage,damage);
        if(e!=COMBAT_OK){result={};result.error=e;out=result;return e;}
        DefenseResult defense{};defense_value(r,damage.raw_damage,i.defense,defense);
        result.critical=damage.critical;result.blocked=defense.blocked;
        result.raw_damage=damage.raw_damage;result.damage_reduction=defense.damage_reduction;result.final_damage=defense.final_damage;
    }
    out=result;
    return COMBAT_OK;
}
}
bool valid_rule(const Rule& r) noexcept {
    if(r.stages&~COMBAT_OFFENSE_ALL)return false;
    uint32_t seen=0;
    bool ended=false;
    for(auto stage:r.mitigation){
        if(!stage){ended=true;continue;}
        if(ended||stage>COMBAT_BLOCK||(seen&(1u<<stage)))return false;
        seen|=1u<<stage;
    }
    return (r.defense_rule==COMBAT_ATTACK_MINUS_DEFENSE||r.defense_rule==COMBAT_ARMOR_RATIO)&&
        nonnegative(r.armor_scale)&&r.armor_scale>0&&nonnegative(r.range_m)&&angle(r.half_angle_deg)&&
        probability(r.hit_probability)&&nonnegative(r.damage_multiplier)&&probability(r.critical_rate)&&
        nonnegative(r.critical_multiplier)&&r.critical_multiplier>=1;
}
Error calculate_hit(const Rule& r,const HitInput& i,std::uint32_t& out) noexcept {
    if(!valid_rule(r)||!valid_hit(i))return COMBAT_INVALID_ARGUMENT;
    out=hit_value(r,i);return COMBAT_OK;
}
Error calculate_damage(const Rule& r,const DamageInput& i,DamageResult& out) noexcept {
    if(!valid_rule(r)||!valid_damage(i))return COMBAT_INVALID_ARGUMENT;
    return damage_value(r,i,out);
}
Error calculate_defense(const Rule& r,float raw,const DefenseInput& i,DefenseResult& out) noexcept {
    if(!valid_rule(r)||!nonnegative(raw)||!valid_defense(i))return COMBAT_INVALID_ARGUMENT;
    defense_value(r,raw,i,out);return COMBAT_OK;
}
Error calculate_effect(const EffectInput& i,EffectResult& out) noexcept {
    if(!nonnegative(i.current_value)||!nonnegative(i.max_value)||i.current_value>i.max_value||!std::isfinite(i.delta))
        return COMBAT_INVALID_ARGUMENT;
    const auto next=static_cast<float>(std::clamp(double(i.current_value)+i.delta,0.0,double(i.max_value)));
    out={next,next-i.current_value,(i.current_value>0&&next==0)?1u:0u};return COMBAT_OK;
}
Error resolve_attack(const Rule& r,const AttackInput& i,AttackResult& out) noexcept {
    if(!valid_rule(r)){out={};out.error=COMBAT_INVALID_ARGUMENT;return out.error;}
    return resolve_valid_rule(r,i,out);
}
Error resolve_attacks(const Rule& r,std::span<const AttackInput> inputs,std::span<AttackResult> out) noexcept {
    if(!valid_rule(r)||inputs.size()!=out.size())return COMBAT_INVALID_ARGUMENT;
    // 一次校验共享规则；每条输入独立，不维护角色状态、不做累计伤害。
    for(std::size_t n=0;n<inputs.size();++n)resolve_valid_rule(r,inputs[n],out[n]);
    return COMBAT_OK;
}
Error query_targets(const TargetQuery& q,std::span<const TargetCandidate> candidates,std::span<std::uint32_t> out) noexcept {
    if(out.size()!=candidates.size()||!std::isfinite(q.origin_x)||!std::isfinite(q.origin_z)||
        !nonnegative(q.radius_m)||(q.shape!=COMBAT_TARGET_CIRCLE&&q.shape!=COMBAT_TARGET_SECTOR))
        return COMBAT_INVALID_ARGUMENT;
    const bool sector=q.shape==COMBAT_TARGET_SECTOR;
    double fx=0,fz=0,cos_limit=-1;
    if(sector) {
        if(!std::isfinite(q.forward_x)||!std::isfinite(q.forward_z)||!angle(q.half_angle_deg))return COMBAT_INVALID_ARGUMENT;
        const double len=std::hypot(double(q.forward_x),double(q.forward_z));
        if(len==0)return COMBAT_INVALID_ARGUMENT;
        fx=q.forward_x/len;fz=q.forward_z/len;
        cos_limit=q.half_angle_deg==90?0.0:std::cos(double(q.half_angle_deg)*std::numbers::pi/180.0);
    }
    for(const auto& c:candidates)
        if(!c.id||!std::isfinite(c.x)||!std::isfinite(c.z))return COMBAT_INVALID_ARGUMENT;
    const double radius2=double(q.radius_m)*q.radius_m;
    for(std::size_t n=0;n<candidates.size();++n){
        const double dx=double(candidates[n].x)-q.origin_x,dz=double(candidates[n].z)-q.origin_z,d2=dx*dx+dz*dz;
        bool match=d2<=radius2;
        if(match&&sector&&d2>0&&q.half_angle_deg<180){
            const double cosine=(dx*fx+dz*fz)/std::sqrt(d2);
            match=cosine>=cos_limit-1e-12; // 角度边界数值容差
        }
        out[n]=match?1u:0u;
    }
    return COMBAT_OK;
}
}
