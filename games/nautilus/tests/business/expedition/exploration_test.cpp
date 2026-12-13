#include "nautilus/business/expedition/exploration.hpp"
#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>

using namespace nautilus;
using namespace nautilus::business::expedition::exploration;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

static void check_gather(const std::filesystem::path& root){
    const auto rules=load_game_config(root);
    CHECK(!plan_gather({11,NAUTILUS_FOUND_BERRY},1,rules));
    CHECK(!plan_gather({11,NAUTILUS_FOUND_WATER},0,rules));
    const auto fruit=plan_gather({11,NAUTILUS_FOUND_BERRY},0,rules);
    CHECK(fruit&&fruit->item==rules.items.inventory.roles.berry&&fruit->regrow_s==rules.regrow);

    auto host=GameHost::create_local(root,42,11,22,1);
    const auto binding=host->online_players().at(11);
    auto& scene=host->local_surface();
    // 随身工具重 500 克。逐包填满剩余容量，再验证采集不能越过负重限制。
    host->apply_section("items.inventory.defaults.bag_weight_g","500",false);
    for(int i=0;i<6&&host->grant_item(binding,"nautilus_wood",1);++i){}
    CHECK(!host->grant_item(binding,"nautilus_stone",1));
    const auto version=scene.inventory_revision();
    CHECK(host->submit_input(0,0,0,NAUTILUS_GATHER_STONE)==NAUTILUS_OK);
    host->update(40);
    CHECK(scene.resources()[1].ready==0&&scene.home_state().stone==0&&scene.inventory_revision()==version);
    CHECK(!(scene.planet_state().collection_mask&NAUTILUS_FOUND_STONE));
    CHECK(!host->services().survey(binding,NAUTILUS_FOUND_STONE));
    host->apply_section("items.inventory.defaults.bag_weight_g","2000",false);
    CHECK(host->submit_input(0,0,0,NAUTILUS_GATHER_STONE)==NAUTILUS_OK);
    host->update(40);
    CHECK(scene.resources()[1].ready>0&&scene.home_state().stone==1);
    CHECK(scene.planet_state().collection_mask&NAUTILUS_FOUND_STONE);
    const auto fact=host->services().survey(binding,NAUTILUS_FOUND_STONE);
    CHECK(fact&&fact->character==11&&fact->planet==22);
    CHECK(host->submit_input(0,0,0,NAUTILUS_GATHER_STONE)==NAUTILUS_OK);
    host->update(40);
    CHECK(scene.home_state().stone==1&&host->services().survey(binding,NAUTILUS_FOUND_STONE)==fact);
    const auto restored=GameHost::restore(root,host->save());
    CHECK(restored->services().discovery(fact->fact_id)==fact);
    CHECK(restored->local_surface().resources()[1].ready==scene.resources()[1].ready);
}

static void check_records(){
    constexpr uint32_t wood=NAUTILUS_FOUND_WOOD;
    Service service;
    CHECK(!service.survey(0,22,wood)&&!service.survey(11,0,wood));
    CHECK(!service.survey(11,22,wood|NAUTILUS_FOUND_STONE)&&!service.survey(11,22,256));
    const auto first=service.survey(11,22,wood);
    CHECK(first&&service.survey(11,22,wood)==first&&service.fact(first->fact_id)==first);
    CHECK(!service.view(12,22,wood,true)&&!service.fact(0));
    CHECK(service.publish(*first,"杉木林",Scope::party));
    CHECK(service.view(12,22,wood,true)->name=="杉木林"&&!service.view(12,22,wood));
    CHECK(!service.grant(12,13,22,wood,false)&&service.grant(11,12,22,wood,true));
    CHECK(service.grant(12,13,22,wood,false)&&!service.grant(13,14,22,wood,true));
    CHECK(!service.find(13,22,wood)&&service.view(13,22,wood));
    const auto second=service.survey(12,22,wood);
    CHECK(second&&second!=first&&!service.publish(*second,"改名",Scope::everyone));
    CHECK(service.publish(*first,"杉木林",Scope::everyone)&&service.view(14,22,wood));
    const auto other=service.survey(12,23,wood);
    CHECK(other&&other!=second&&service.view(12,23,wood)->first_character==12&&!service.view(11,23,wood));
    CHECK(service.references_character(13)&&!service.references_character(14));
    CHECK(service.references_planet(22)&&!service.references_planet(24));
    CHECK(!service.valid_for([](auto c){return c!=13;},[](auto){return true;}));
    CHECK(!service.valid_for([](auto){return true;},[](auto p){return p!=23;}));

    const auto saved=YAML::Dump(service.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.survey(12,22,wood)==second);
    CHECK(restored.view(12,22,wood)->can_share&&!restored.view(13,22,wood)->can_share);
    auto bad=YAML::Load(saved);
    bad[1]["character"]=11;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[0]["scope"]=42;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[0]["fact_id"]=2;
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);
}

int main(int argc,char** argv){
    CHECK(argc==2);
    check_gather(argv[1]);
    check_records();
}
