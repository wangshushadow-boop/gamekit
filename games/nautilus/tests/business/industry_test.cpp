#include "../character_checks.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<std::endl;std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.create_planet({7,42,1,false}));
    CHECK(host.place_planet(7,{1,2000})&&host.define_scene({1,SceneKind::surface,true}));
    for(auto id:{11u,12u}){
        if(id==11)CHECK(host.create_instance(id,1)&&host.mount_instance(id,{1,7}));
        CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
    }
    const auto a=host.attach_player(11,11,{1,11}),b=host.attach_player(12,12,{1,11});
    CHECK(a&&b);
    auto& services=host.services();
    CHECK(host.claim_planet(11,7));
    CHECK(host.grant_item(*a,"nautilus_wood",20)&&host.grant_item(*a,"nautilus_stone",15));
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto draft=services.plan_build(*a,130,kind,{cell},cell+1);
        CHECK(draft);
        CHECK(services.build(*a,*draft));
        return draft->building.id;
    };
    const auto home=build(2,0),store=build(3,2),farm=build(4,4);
    CHECK(services.move_in(*a,100,home));
    CHECK(services.employ(*a,1,{{100,farm}},1,true));
    CHECK(services.connect(*a,0,{{store,farm,true,false,4}}));
    CHECK(services.distribute(*a,1,{{store,10,0}},{{farm,{5,0,2},1,store}}));
    CHECK(host.grant_item(*a,"nautilus_seed",1));
    auto job=services.start_job(*a,farm);
    CHECK(job&&host.advance_time(50)&&services.advance_job(farm,1));
    CHECK(services.jobs(farm)->work_ms==1000);
    CHECK(services.connect(*a,1,{})&&services.employ(*a,2,{{100,farm}},1,true));
    CHECK(host.advance_time(1800)&&services.advance_job(farm,2));
    CHECK(services.jobs(farm)->work_ms==1000);
    CHECK(services.connect(*a,2,{{store,farm,true,false,4}})&&services.employ(*a,3,{{100,farm}},1,true));
    CHECK(services.distribute(*a,3,{{store,10,0}},{{farm,{5,0,2},1,store}}));
    CHECK(host.advance_time(3400)&&services.advance_job(farm,3));
    const auto ready=services.jobs(farm);
    const auto item=ready->jobs.front();
    CHECK(item.state(ready->work_ms)==gamekit::production::JobState::ready);
    // 填满背包的重量或格数，未入包前成品和任务仍可恢复。
    for(auto amount:{100u,10u,1u})for(int i=0;i<150&&host.grant_item(*a,"nautilus_berry",amount);++i){}
    CHECK(!host.grant_item(*a,"nautilus_spirit_herb",2));
    CHECK(!services.finish_job(*a,farm,item.job_id,item.revision)&&services.jobs(farm)==ready);
    auto loaded=GameHost::restore(argv[1],host.save(),false);
    const auto owner=loaded->attach_player(11,11,a->address);
    CHECK(owner&&loaded->services().jobs(farm)==ready);
    loaded->apply_section("items.inventory.defaults.bag_weight_g","128000",false);
    loaded->apply_section("items.inventory.defaults.bag_slots","64",false);
    CHECK(loaded->services().finish_job(*owner,farm,item.job_id,item.revision));
    CHECK(!loaded->services().finish_job(*owner,farm,item.job_id,item.revision));
}
