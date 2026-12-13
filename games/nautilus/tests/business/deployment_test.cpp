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
    using Duty=business::civilization::npc::Duty;
    CHECK(services.create_party(*a)&&services.create_party(*b));
    const InstanceBinding rivals[]={*b,*a};
    CHECK(services.open_contest({7,1,10,11},rivals));
    const auto alarm=services.incident(services.contest(7,1)->response_id);
    CHECK(alarm&&host.advance_time(alarm->arrival));
    CHECK(services.reinforcements().empty());
    auto check=[&](const SurfaceScene& scene){
        size_t workers=0,police=0;
        for(const auto& order:scene.npc_orders()){
            const auto ids=scene.npc_entities(order);
            if(order.duty==Duty::work&&order.id==100)workers+=ids.size();
            if(order.duty==Duty::reinforcement&&order.id==alarm->response_id)police+=ids.size();
        }
        CHECK(workers==1&&police==alarm->policy.count);
    };
    check(host.surface_scene(11));
    CHECK(services.deploy(a->address));
    host.update(20);
    check(host.surface_scene(11));
    auto restored=GameHost::restore(argv[1],host.save(),false);
    CHECK(restored->activate_instance(a->address)&&restored->services().deploy(a->address));
    check(restored->surface_scene(11));
    CHECK(host.create_planet({8,42,1,true})&&host.place_planet(8,{1,5000}));
    CHECK(host.create_instance(21,1)&&host.mount_instance(21,{1,8}));
    const auto event=services.schedule_event({1,1,42,0,50,2});
    CHECK(event&&event->planet==8);
    // 双方在线的地面战必须先决出胜负。一方离线后，留守方可撤离并结束警情。
    CHECK(!host.move_player(*a,{1,21})&&!services.withdraw_invasion(*a,alarm->response_id));
    CHECK(host.disconnect_player(*b)&&services.withdraw_invasion(*a,alarm->response_id));
    CHECK(!services.active_contest(11)&&!services.active_contest(12));
    const auto returning=host.attach_player(12,12,b->address);
    CHECK(returning);
    auto first=host.move_player(*a,{1,21}),second=host.move_player(*returning,{1,21});
    CHECK(first&&second);
    CHECK(services.deploy(first->address));
    const auto& scene=host.surface_scene(21);
    const auto orders=scene.npc_orders();
    CHECK(orders.size()==1&&orders[0].duty==Duty::boss&&scene.npc_entities(orders[0]).size()==1);
    host.update(20);
    CHECK(services.finish_event(1,1,WorldServices::Outcome::defeated)&&services.deploy(first->address));
    CHECK(scene.npc_orders().empty());
}
