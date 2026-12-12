#include "gamekit/equipment/template_loader.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <utility>
using namespace gamekit::equipment;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);auto dir=std::filesystem::path(argv[1]),tmp=std::filesystem::path(argv[2]);
    auto d=load_template(dir/"example.yaml"),s=load_template(dir/"steel_sword.yaml"),h=load_template(dir/"iron_helmet.yaml");
    CHECK(d&&s&&h&&d.value.id=="equipment.iron_sword"&&d.value.item_definition_id=="iron_sword"&&d.value.slot=="main_hand");
    CHECK(d.value.modifiers.size()==1&&d.value.modifiers[0].value==8&&s.value.modifiers[0].value==15&&h.value.slot=="head");
    const std::string base="schema_version: 1\nid: eq.test\nitem_definition_id: test\nslot: main_hand\nmodifiers:\n  - attribute: attack\n    operation: add\n    value: 8\n";
    auto test=[&](std::string text,bool ok){
        {std::ofstream out(tmp);out<<text;CHECK(out.good());}
        CHECK(static_cast<bool>(load_template(tmp))==ok);
    };
    test(base,true);test(base+"unknown: 1\n",false);test(base+"id: duplicate\n",false);
    test(base+"  - attribute: attack\n    operation: add\n    value: 1\n",false);
    for(const auto& [from,to]:{std::pair{"main_hand","invalid!"},std::pair{"attack","unknown!"},std::pair{"operation: add","operation: unknown"},std::pair{"value: 8","value: .nan"}}){
        auto text=base;text.replace(text.find(from),std::string(from).size(),to);test(text,false);
    }
    CHECK(load_layout(dir/"slots.yaml").value.size()==2);
    auto invalid_layout=[&](const std::string& text){
        {std::ofstream out(tmp);out<<text;CHECK(out.good());}
        CHECK(load_layout(tmp).error==EquipmentError::parse_error);
    };
    invalid_layout("schema_version: 1\nslots: [{name: port, categories: [module, module]}]");
    invalid_layout("schema_version: 1\nslots: [{name: port, categories: []}]");
    invalid_layout("schema_version: 1\nslots: [{name: port, categories: [a]}, {name: port, categories: [b]}]");
    std::filesystem::remove(tmp);CHECK(load_template(tmp).error==EquipmentError::io_error);
}
