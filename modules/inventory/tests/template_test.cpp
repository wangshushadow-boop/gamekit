#include "gamekit/inventory/template_loader.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
using namespace gamekit::inventory;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);
    auto dir=std::filesystem::path(argv[1]), tmp=std::filesystem::path(argv[2]);
    auto s=load_template(dir/"example.yaml"),b=load_template(dir/"bread.yaml");
    CHECK(s && b && s.value.id=="iron_sword" && s.value.max_stack==1 && s.value.unit_weight_g==1500);
    CHECK(s.value.name=="铁剑" && s.value.category=="weapon" && s.value.presentation.asset_id=="weapon.iron_sword");
    CHECK(b.value.max_stack==20 && b.value.unit_weight_g==200);
    std::string base="schema_version: 1\nid: test\nname: Test\ncategory: food\nmax_stack: 20\nunit_weight_g: 200\n";
    auto test=[&](const std::string& data,bool expected){
        {std::ofstream out(tmp);out<<data;CHECK(out.good());}
        CHECK(static_cast<bool>(load_template(tmp))==expected);
    };
    test(base,true);test(base+"unknown: 1\n",false);test(base+"id: duplicate\n",false);
    test(base+"---\nid: x\n",false);test("schema_version: 1\nid: test\n",false);
    for(auto replacement:{"0","-1","1.5","4294967296","\"20\""}){
        auto data=base;data.replace(data.find("max_stack: 20"),13,std::string("max_stack: ")+replacement);test(data,false);
    }
    auto data=base;data.replace(data.find("unit_weight_g: 200"),18,"unit_weight_g: -1");test(data,false);
    std::filesystem::remove(tmp);CHECK(load_template(tmp).error==InventoryError::io_error);
}
