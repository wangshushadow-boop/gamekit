#include "gamekit/combat/combat_calculator.hpp"
#include "gamekit/combat/template_loader.hpp"
#include <iostream>
using namespace gamekit::combat;
int main(int argc,char** argv){
    if(argc!=2)return 1;
    auto d=load_template(argv[1]);if(!d)return 1;
    AttackInput input{{COMBAT_HIT_GEOMETRY,0,1.5f,0,.5f},{20,.5f},{5,0,0,.5f,.5f}};
    AttackResult result{};
    if(resolve_attack(d.value.rule,input,result)!=COMBAT_OK)return 1;
    std::cout<<"命中: "<<result.hit<<" 原始伤害: "<<result.raw_damage<<" 最终伤害: "<<result.final_damage<<'\n';
    return result.hit&&result.final_damage==15?0:1;
}
