#include "gamekit/combat/combat.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace gamekit::combat;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(){
    Rule r{COMBAT_ATTACK_MINUS_DEFENSE,100,1.8f,60,1,1,0,2,COMBAT_OFFENSE_ALL,{COMBAT_ARMOR,COMBAT_RESISTANCE,COMBAT_BLOCK}};
    AttackInput i{{COMBAT_HIT_GEOMETRY,0,1.8f,60,0.5f},{20,0.5f},{5,0,0,0.5f,0.5f}};
    AttackResult out{};
    CHECK(resolve_attack(r,i,out)==COMBAT_OK&&out.hit==1&&out.raw_damage==20&&out.final_damage==15&&out.damage_reduction==5);
    // 采样区间左闭右开，等于概率阈值时不触发。
    auto boundary=r;
    boundary.hit_probability=.5f;
    CHECK(resolve_attack(boundary,i,out)==COMBAT_OK&&!out.hit&&out.raw_damage==0);
    boundary.hit_probability=std::nextafter(.5f,1.f);
    boundary.critical_rate=.5f;
    CHECK(resolve_attack(boundary,i,out)==COMBAT_OK&&out.hit&&!out.critical&&out.final_damage==15);
    i.hit.distance_m=1.81f;CHECK(resolve_attack(r,i,out)==0&&!out.hit&&out.final_damage==0);
    i.hit.distance_m=1;i.hit.angle_deg=61;CHECK(resolve_attack(r,i,out)==0&&!out.hit);
    i.hit.mode=COMBAT_HIT_EXTERNAL;i.hit.external_hit=1;
    CHECK(resolve_attack(r,i,out)==0&&out.hit&&out.final_damage==15);
    i.hit.external_hit=0;CHECK(resolve_attack(r,i,out)==0&&!out.hit);
    i.hit.external_hit=1;r.hit_probability=0;CHECK(resolve_attack(r,i,out)==0&&!out.hit);
    r.hit_probability=1;r.critical_rate=1;
    CHECK(resolve_attack(r,i,out)==0&&out.critical&&out.raw_damage==40&&out.final_damage==35);
    i.defense.resistance=.2f;i.defense.block_rate=1;i.defense.block_damage_multiplier=.5f;
    CHECK(resolve_attack(r,i,out)==0&&out.blocked&&std::abs(out.final_damage-14)<1e-5);
    auto custom=r;
    custom.stages=0;
    custom.damage_multiplier=10;
    custom.hit_probability=0;
    custom.mitigation[0]=COMBAT_RESISTANCE;
    custom.mitigation[1]=COMBAT_ARMOR;
    custom.mitigation[2]=0;
    CHECK(!resolve_attack(custom,i,out)&&out.hit&&!out.critical&&!out.blocked&&out.final_damage==11);
    custom.mitigation[0]=COMBAT_ARMOR;custom.mitigation[1]=COMBAT_RESISTANCE;
    CHECK(!resolve_attack(custom,i,out)&&out.final_damage==12);
    custom.mitigation[1]=COMBAT_ARMOR;
    CHECK(!valid_rule(custom));
    custom.mitigation[0]=0;
    CHECK(!valid_rule(custom));
    custom.mitigation[1]=0;
    CHECK(!resolve_attack(custom,i,out)&&out.final_damage==20);
    custom.stages=128;
    CHECK(!valid_rule(custom));
    r.defense_rule=COMBAT_ARMOR_RATIO;r.critical_rate=0;i.defense={100,0,0,.5f,.5f};
    CHECK(resolve_attack(r,i,out)==0&&out.final_damage==10);
    r.defense_rule=COMBAT_ATTACK_MINUS_DEFENSE;CHECK(resolve_attack(r,i,out)==0&&out.final_damage==0&&!out.blocked);
    uint32_t hit=99;
    CHECK(calculate_hit(r,i.hit,hit)==0&&hit==1);
    DamageResult damage{};CHECK(calculate_damage(r,i.damage,damage)==0&&damage.raw_damage==20);
    DefenseResult defense{};CHECK(calculate_defense(r,20,{5,0,0,.5f,.5f},defense)==0&&defense.final_damage==15);
    i.damage.attack=-1;CHECK(resolve_attack(r,i,out)==COMBAT_INVALID_ARGUMENT&&out.error==COMBAT_INVALID_ARGUMENT);
    i.damage.attack=std::numeric_limits<float>::max();r.damage_multiplier=2;
    CHECK(resolve_attack(r,i,out)==COMBAT_OVERFLOW&&out.error==COMBAT_OVERFLOW);
    r.damage_multiplier=1;i.damage.attack=20;i.defense.defense=5;
    std::array<AttackInput,3> inputs{i,i,i};inputs[1].hit.external_hit=0;inputs[2].damage.critical_roll=1;
    std::array<AttackResult,3> rows{};
    CHECK(resolve_attacks(r,inputs,rows)==0&&rows[0].final_damage==15&&!rows[1].hit&&rows[2].error==COMBAT_INVALID_ARGUMENT);
    // 同一批输入可逐次替换规则，非法倍率不得覆盖上一次批量结果。
    auto tuned = r;
    tuned.damage_multiplier = 2;
    CHECK(resolve_attacks(tuned, inputs, rows) == COMBAT_OK && rows[0].final_damage == 35);
    tuned.damage_multiplier = std::numeric_limits<float>::quiet_NaN();
    CHECK(resolve_attacks(tuned, inputs, rows) == COMBAT_INVALID_ARGUMENT && rows[0].final_damage == 35);
    CHECK(resolve_attacks(r, inputs, rows) == COMBAT_OK && rows[0].final_damage == 15);
    CHECK(resolve_attacks(r,inputs,std::span<AttackResult>{rows}.first(2))==COMBAT_INVALID_ARGUMENT);
    CHECK(resolve_attacks(r,{},{})==0);
    auto invalid=r;invalid.armor_scale=0;CHECK(resolve_attacks(invalid,inputs,rows)==COMBAT_INVALID_ARGUMENT&&rows[0].final_damage==15);
    // 批量中每一行都必须与同一输入单独结算的结果一致，包括错误行。
    for (std::size_t n = 0; n < inputs.size(); ++n) {
        AttackResult single{};
        CHECK(resolve_attack(r, inputs[n], single) == rows[n].error);
        CHECK(single.hit == rows[n].hit && single.critical == rows[n].critical && single.blocked == rows[n].blocked);
        CHECK(single.raw_damage == rows[n].raw_damage && single.damage_reduction == rows[n].damage_reduction &&
              single.final_damage == rows[n].final_damage);
    }
    std::cout<<"combat pure calculation tests passed\n";
}
