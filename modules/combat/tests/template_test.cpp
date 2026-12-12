#include "gamekit/combat/template_loader.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
using namespace gamekit::combat;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);
    const auto dir=std::filesystem::path(argv[1]),tmp=std::filesystem::path(argv[2]);
    auto a=load_template(dir/"example.yaml"),b=load_template(dir/"armor_ratio.yaml");
    CHECK(a&&b&&a.value.id=="melee_basic"&&a.value.rule.range_m==1.8f&&b.value.rule.defense_rule==COMBAT_ARMOR_RATIO);
    const std::string base="schema_version: 1\nid: test\nrule:\n  stages: [hit, scale, critical]\n  mitigation: [armor, resistance, block]\n  defense_rule: armor_ratio\n  armor_scale: 100\n  range_m: 2\n  half_angle_deg: 90\n  hit_probability: 1\n  damage_multiplier: 1\n  critical_rate: 0\n  critical_multiplier: 2\n";
    auto test=[&](const std::string& s,bool ok){
        {std::ofstream stream(tmp);stream<<s;CHECK(stream.good());}
        CHECK(static_cast<bool>(load_template(tmp))==ok);
    };
    test(base,true);test(base+"  unknown: 1\n",false);test(base+"  range_m: 3\n",false);
    test(base+"---\nid: second\n",false);
    for(const auto& [from,to]:{std::pair{"armor, resistance","block, resistance"},std::pair{"hit, scale","hit, hit"},std::pair{"critical]","bad]"},std::pair{"armor_scale: 100","armor_scale: 0"},std::pair{"range_m: 2","range_m: -1"},
        std::pair{"critical_rate: 0","critical_rate: 2"},std::pair{"hit_probability: 1","hit_probability: \"1\""},
        std::pair{"armor_ratio","unknown"},std::pair{"half_angle_deg: 90","half_angle_deg: .nan"}}){
        auto s=base;s.replace(s.find(from),std::string(from).size(),to);test(s,false);
    }
    std::filesystem::remove(tmp);CHECK(load_template(tmp).error==COMBAT_IO_ERROR);
}
