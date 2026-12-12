#include "nautilus/game_host.hpp"
#include <cmath>
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    auto first=GameHost::create_local(root,42,11,22,NAUTILUS_FOREST),second=GameHost::create_local(root,42,11,22,NAUTILUS_FOREST);
    auto& u=*first;auto& same=*second;
    const auto cfg=load_universe_config(root/"templates/universe.yaml");
    CHECK(u.state().home_planet_id==22&&u.state().current_planet_id==22);
    CHECK(u.planets().size()==same.planets().size()&&u.planets().size()>100);
    uint64_t target=0,public_id=0;
    for(size_t i=0;i<u.planets().size();++i){
        const auto a=u.planets()[i].data;const auto b=same.planets()[i].data;
        CHECK(a.planet_id==b.planet_id&&a.x==b.x&&a.y==b.y&&a.z==b.z&&a.seed==b.seed&&a.style==b.style);
        if(a.status==NAUTILUS_UNCLAIMED&&!target&&a.style!=NAUTILUS_FOREST)target=a.planet_id;
        if(a.status==NAUTILUS_PUBLIC)public_id=a.planet_id;
        for(size_t j=0;j<i;++j){
            const auto b=u.planets()[j].data;
            CHECK(a.planet_id!=b.planet_id);
            CHECK(std::hypot(double(a.x-b.x),double(a.y-b.y),double(a.z-b.z))>=cfg.min_planet_distance);
        }
    }
    CHECK(target&&public_id);
    CHECK(u.local_surface().bind_quickslot(3,NAUTILUS_GEAR_TOOL+1)==0);
    auto bound=GameHost::restore(root,u.save());
    CHECK(bound->local_surface().quickbar().slots[3]==NAUTILUS_GEAR_TOOL+1);
    CHECK(bound->travel(target,NAUTILUS_VISIT)==0&&bound->local_surface().quickbar().slots[3]==NAUTILUS_GEAR_TOOL+1);
    nautilus_weather_state home{},again{},other{},later{};
    CHECK(u.get_weather(22,home)&&same.get_weather(22,again)&&u.get_weather(target,other));
    CHECK(home.type==again.type&&home.remaining_s==again.remaining_s&&home.temperature_c==again.temperature_c);
    CHECK(home.seasonal_moisture==again.seasonal_moisture);
    // 以固定段长隔离季节权重；跨种子统计同样基础权重的晴天与雨天。
    const ClimateTemplate seasons{180,0,20,{
        {NAUTILUS_CLEAR,1,20,20,1,.3,1,false},{NAUTILUS_RAIN,1,20,20,2,.9,1,false}}};
    int dry_rain=0,wet_rain=0;
    for(uint32_t seed=0;seed<64;++seed){
        for(uint64_t slot=0;slot<32;++slot){
            const auto w=weather_at(seasons,seed,22,slot*1000+500).state;
            CHECK(w.seasonal_moisture>=0&&w.seasonal_moisture<=1);
            if(w.type==NAUTILUS_RAIN && w.seasonal_moisture<.25)++dry_rain;
            if(w.type==NAUTILUS_RAIN && w.seasonal_moisture>.75)++wet_rain;
        }
    }
    CHECK(wet_rain>2*dry_rain && dry_rain>0);
    CHECK(home.day_fraction!=other.day_fraction||home.type!=other.type||home.temperature_c!=other.temperature_c);
    for(int i=0;i<50;++i)u.update(200);
    CHECK(u.get_weather(target,later)&&later.day_fraction!=other.day_fraction);
    // 在一个刚创建的家园用原生业务操作放置建筑。
    auto local=GameHost::create_local(root,42,11,22,NAUTILUS_FOREST);auto& game=*local;
    CHECK(game.submit_input(0,1,0,0)==0);
    for(int i=0;i<300&&game.local_surface().snapshot().actors[0].f.z<.995;++i)game.update(20);
    game.pause_local();CHECK(game.local_surface().snapshot().actors[0].f.z>.99);
    auto act=[&](uint32_t action){CHECK(game.submit_input(0,0,0,action)==0);game.update(20);};
    act(NAUTILUS_GATHER_WOOD);act(NAUTILUS_CRAFT_BENCH);act(NAUTILUS_PLACE_BENCH);
    CHECK(game.local_surface().home_state().building_count==1);
    act(NAUTILUS_INTERACT);act(NAUTILUS_SELL_BERRY);act(NAUTILUS_BUY_SEED);act(NAUTILUS_BUY_TOOL);act(NAUTILUS_EQUIP_TOOL);
    CHECK(game.local_surface().shop().gold==6&&game.local_surface().shop().seeds==1&&game.local_surface().snapshot().actors[0].attack==9);
    const auto before=game.local_surface().shop();const auto source=game.local_surface().capture_planet(game.state().tick);
    CHECK(game.travel(public_id,NAUTILUS_RELOCATE)==NAUTILUS_DENIED&&game.state().home_planet_id==22);
    CHECK(game.travel(UINT64_MAX,NAUTILUS_VISIT)==NAUTILUS_UNKNOWN_PLANET);
    CHECK(game.travel(target,NAUTILUS_VISIT)==0&&game.state().current_planet_id==target&&game.state().home_planet_id==22);
    CHECK(game.local_surface().shop().gold==before.gold&&game.local_surface().shop().seeds==before.seeds&&game.local_surface().shop().tool_equipped==1);
    CHECK(game.local_surface().shop().merchant_tool_stock==1&&game.local_surface().home_state().building_count==0);
    act(NAUTILUS_PLANT);CHECK(game.local_surface().snapshot().message!=NAUTILUS_OWNERSHIP_REQUIRED);
    CHECK(game.travel(target,NAUTILUS_RELOCATE)==0&&game.state().home_planet_id==target);
    CHECK(game.planets()[0].data.status==NAUTILUS_ABANDONED&&game.planets()[0].data.owner_id==0);
    CHECK(game.local_surface().bushes().size()==2&&game.local_surface().shop().seeds==0);
    CHECK(game.travel(22,NAUTILUS_VISIT)==0&&game.local_surface().home_state().building_count==1);
    CHECK(game.local_surface().shop().merchant_gold==source.merchant_gold&&game.local_surface().shop().merchant_tool_stock==0&&game.local_surface().shop().gold==before.gold);
    CHECK(game.travel(22,NAUTILUS_RELOCATE)==0&&game.state().home_planet_id==22);
    CHECK(game.travel(22,NAUTILUS_ABANDON)==0&&game.state().home_planet_id==0&&game.local_surface().home_state().building_count==1);
    const auto saved=game.save();auto restored=GameHost::restore(root,saved);
    CHECK(restored->state().home_planet_id==0&&restored->state().current_planet_id==22&&restored->state().tick==game.state().tick);
    CHECK(restored->local_surface().shop().gold==before.gold&&restored->local_surface().home_state().building_count==1);
    CHECK(restored->travel(target,NAUTILUS_RELOCATE)==0&&restored->local_surface().bushes().size()==2&&restored->state().home_planet_id==target);
    CHECK(restored->local_surface().shop().gold==before.gold);
    // 原家园处于休眠状态，损坏的设施仍必须在加载时被拒绝，不能延迟到访问时发现。
    const auto valid=restored->save();
    auto rejects_facility=[&](uint32_t kind,const char* records){
        auto data=YAML::Load(valid);
        auto progress=data["instances"][0]["data"]["progress"];
        const auto building=progress["buildings"][0]["id"].as<uint64_t>();CHECK(building);
        progress["buildings"][0]["kind"]=kind;
        progress["facilities"]=YAML::Load(records);
        for(auto row:progress["facilities"])if(row["building_id"].as<uint64_t>()==1)row["building_id"]=building;
        try{GameHost::restore(root,YAML::Dump(data));}
        catch(const std::exception&){return true;}
        return false;
    };
    CHECK(rejects_facility(NAUTILUS_FARMLAND,"[{building_id: 2, task_id: herb, ready_at_ms: 1}]"));
    CHECK(rejects_facility(NAUTILUS_WAREHOUSE,R"([{building_id: 1, items: [
        {definition_id: nautilus_wood, quantity: 1, slot_index: 0},
        {definition_id: nautilus_stone, quantity: 1, slot_index: 0}]}])"));
    CHECK(rejects_facility(NAUTILUS_WAREHOUSE,
        "[{building_id: 1, items: [{definition_id: nautilus_wood, quantity: 4294967295, slot_index: 0}]}]"));
    CHECK(rejects_facility(NAUTILUS_FURNACE,R"([{building_id: 1, task_id: nautilus_healing_pill, ready_at_ms: 1},
        {building_id: 1, task_id: nautilus_healing_pill, ready_at_ms: 1}])"));
    CHECK(rejects_facility(NAUTILUS_FURNACE,"[{building_id: 1, task_id: pill, ready_at_ms: -1}]"));
    CHECK(rejects_facility(NAUTILUS_BENCH,"[{building_id: 1, task_id: herb, ready_at_ms: 1}]"));
    bool rejected=false;try{GameHost::restore(root,"schema_version: 999");}catch(const std::exception&){rejected=true;}CHECK(rejected);
    std::cout<<"GameHost: deterministic sectors, independent weather, ownership, travel, split persistence passed\n";
}
