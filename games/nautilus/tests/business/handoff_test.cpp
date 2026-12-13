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
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto draft=services.plan_build(*a,130,kind,{cell},cell+1);
        CHECK(draft);
        CHECK(services.build(*a,*draft));
        return draft->building.id;
    };
    const auto home=build(2,0),store=build(3,2),farm=build(4,4),plant=build(7,6);
    CHECK(services.move_in(*a,100,home));
    CHECK(services.start_shift(*a,1,{{100,farm}}));
    CHECK(services.connect(*a,0,{{plant,store,true,false,0},{store,farm,true,false,4}}));
    CHECK(services.power_grid(*a,1,plant,{{farm,{5,0,2},1,store}}));

    const auto job=services.start_job(*a,farm);
    using Care=WorldServices::CareAction;
    CHECK(job&&services.authorize_care(*a,7,12,Care::production,40000));
    CHECK(!services.offline_report(*a)&&services.production_care(*a).size()==1);
    CHECK(services.production_care(*b)==services.production_care(*a));
    CHECK(!services.manage_job(*b,farm,1));
    CHECK(host.disconnect_player(*a)&&!host.disconnect_player(*a));
    CHECK(services.production_care(*a).empty());
    CHECK(host.advance_time(1500)&&!services.manage_job(*b,farm,1));
    const auto next=GameHost::restore(argv[1],host.save(),false);
    auto& svc=next->services();
    CHECK(!next->attach_player(12,11,a->address));
    const auto rejoin=next->attach_player(11,11,a->address);
    CHECK(rejoin&&!svc.offline_report(*a));
    const auto report=svc.offline_report(*rejoin);
    CHECK(report&&report->interval.begin_ms==0&&report->interval.end_ms==30000);
    CHECK(report->energy==1&&report->freight==1&&report->delegations.size()==1);
    CHECK(report->work_ms==svc.jobs(farm)->work_ms&&report->work_ms>0);
    CHECK(report->pending_jobs==std::vector<uint64_t>{job->job_id});
    CHECK(!svc.advance_job(farm,1)&&!svc.supply(farm)->available.energy);
    CHECK(next->disconnect_player(*rejoin)&&next->advance_time(2000));
    const auto again=next->attach_player(11,11,a->address);
    CHECK(again&&svc.offline_report(*again)->work_ms==0&&svc.offline_report(*again)->delegations.empty());
    CHECK(svc.production_care(*again).empty());
    CHECK(svc.jobs(farm)->work_ms==report->work_ms);
    CHECK(svc.finish_job(*again,farm,job->job_id,job->revision));
    CHECK(!svc.finish_job(*again,farm,job->job_id,job->revision));

    // 同一存档走代管分支。授权只允许推进，回到在线时沿用代管游标。
    const auto delegated=GameHost::restore(argv[1],host.save(),false);
    auto& care=delegated->services();
    const auto owner=delegated->attach_player(11,11,a->address);
    const auto agent=delegated->attach_player(12,12,b->address);
    CHECK(owner&&agent&&care.delegate(*owner,7,12,WorldServices::Action::build,true));
    CHECK(care.start_job(*owner,farm));
    CHECK(care.start_shift(*owner,2,{{100,farm}}));
    CHECK(care.power_grid(*owner,2,plant,{{farm,{5,0,2},1,store}}));
    CHECK(delegated->disconnect_player(*owner)&&delegated->advance_time(1600));
    CHECK(care.manage_job(*agent,farm,2)&&!care.manage_job(*agent,farm,2));
    CHECK(!care.finish_job(*agent,farm,job->job_id,job->revision));
    const auto processed=care.jobs(farm);
    const auto online=delegated->attach_player(11,11,a->address);
    CHECK(online&&care.offline_report(*online)->work_ms==2000&&care.jobs(farm)==processed);

    // 供给已经核销，空闲十秒后再批准下一班，只能计入之后的一秒。
    CHECK(delegated->disconnect_player(*online)&&delegated->advance_time(2100));
    const auto resumed=delegated->attach_player(11,11,a->address);
    CHECK(resumed&&care.jobs(farm)->now_ms==42000&&care.jobs(farm)->work_ms==processed->work_ms);
    // 在线等待期间，排班与供电无论谁先到，都从两项齐备时开始计时。
    const auto idle=delegated->save();
    for(bool power_first:{false,true}){
        auto branch=GameHost::restore(argv[1],idle,false);
        auto& live=branch->services();
        const auto who=branch->attach_player(11,11,a->address);
        CHECK(who&&branch->advance_time(2200));
        auto power=[&]{return live.power_grid(*who,3,plant,{{farm,{5,0,2},1,store}});};
        auto staff=[&]{return live.start_shift(*who,3,{{100,farm}});};
        CHECK(power_first?power():staff());
        CHECK(branch->advance_time(2500));
        CHECK(power_first?staff():power());
        CHECK(live.jobs(farm)->now_ms==50000&&live.jobs(farm)->work_ms==processed->work_ms);
        CHECK(branch->advance_time(2550)&&live.advance_job(farm,3));
        CHECK(live.jobs(farm)->work_ms==processed->work_ms+1000);
    }
}
