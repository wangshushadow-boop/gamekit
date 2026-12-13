#include "nautilus/business/civilization/city_services.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::civilization;
using namespace city_services;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto config=YAML::LoadFile(std::string(argv[1])+"/config/trade.yaml");
    const auto gold=config["economy"]["defaults"]["player_gold"].as<uint64_t>();
    const InstanceAddress address{1,7};
    const business::simulation::scene_travel::SceneView scene{address,8,false};
    const InstanceBinding first{address,1,11,21,1},second{address,2,12,22,1};
    const auto character=[](uint64_t id){return id==21||id==22;};
    const auto interior=[&](InstanceAddress a){return a==address;};
    payments::Service ledger;
    Service city;
    const Request request{9,100,3,1};
    CHECK(!city.plan_service(first,scene,request,1,5,ledger,gold));
    CHECK(city.publish({9,Kind::casino,address,3,1,true}));
    CHECK(city.publish({10,Kind::exhibition,address,0,1,true}));
    CHECK(!city.publish({9,Kind::casino,address,6,1,true}));
    CHECK(!city.publish({9,Kind::market,address,3,2,true}));
    CHECK(!city.publish({11,Kind::market,address,1,0,true}));
    const auto offer=city.view(9,21);
    CHECK(offer&&offer->venue.open&&offer->venue.fee==3&&!offer->rules.empty()&&!offer->session);
    CHECK(!city.reserve(first,{{1,8},8,false},9,1,3));
    CHECK(!city.reserve(first,{address,8,true},9,1,3));
    CHECK(city.reserve(first,scene,9,1,3)&&!city.reserve(second,scene,9,3,3));
    CHECK(city.references(21)&&!city.references(22)&&city.references_instance(7));
    CHECK(city.restore(YAML::Load(YAML::Dump(city.save()))));
    CHECK(!city.plan_service(second,scene,request,3,5,ledger,gold));
    CHECK(!city.plan_service(first,scene,{9,100,0,1},3,5,ledger,gold));
    CHECK(!city.plan_service(first,scene,{9,100,3,2},3,5,ledger,gold));
    CHECK(!city.plan_service(first,scene,request,3,5,ledger,2)&&!ledger.receipt(100));
    CHECK(!city.reserve(second,scene,9,3,3)&&city.reserve(second,scene,9,4,3));
    CHECK(!city.plan_service(first,scene,request,4,5,ledger,gold));
    const auto paid=city.plan_service(second,scene,request,4,5,ledger,gold);
    CHECK(paid&&!paid->replayed&&paid->result==6&&paid->payment&&paid->payment->payer_after==gold-3);
    CHECK(city.reserve(first,scene,9,4,3));
    CHECK(!city.view(9,21,100)&&city.view(9,22,100)->distinct_faces==1);
    CHECK(!city.plan_service(first,scene,request,4,5,ledger,gold));
    CHECK(!city.plan_service(second,scene,{9,100,2,1},4,5,ledger,gold));
    const auto free_entry=city.plan_service(first,scene,{10,101,0,1},4,0,ledger,0);
    CHECK(free_entry&&!free_entry->payment&&!ledger.receipt(101));

    // 关门、变价、读档及重新绑定均不得重掷骰子、重扣金币或覆盖原回执。
    CHECK(city.publish({9,Kind::casino,address,4,2,false}));
    CHECK(!city.plan_service(first,scene,{9,102,4,2},5,5,ledger,gold));
    const auto saved=YAML::Dump(city.save()),payments_before=YAML::Dump(ledger.save());
    CHECK(city.restore(YAML::Load(saved))&&ledger.restore(YAML::Load(payments_before)));
    CHECK(city.valid_for(ledger,character,interior)&&!city.valid_for({},character,interior));
    CHECK(!city.valid_for(ledger,character,[](InstanceAddress){return false;}));
    const InstanceBinding reconnect{address,9,12,22,2};
    const auto venues=city.venues(reconnect);
    CHECK(venues.size()==2&&!venues[0].venue.open&&venues[0].session==request&&venues[0].result==6);
    CHECK(!venues[1].session&&!city.venues(first)[0].session&&venues[0].distinct_faces==1);
    const auto replay=city.plan_service(reconnect,scene,request,10,1,ledger,0);
    CHECK(replay&&replay->replayed&&replay->payment&&replay->payment->replayed&&replay->result==6);
    CHECK(YAML::Dump(ledger.save())==payments_before&&YAML::Dump(city.save())==saved);
    auto bad=city.save();
    bad["sessions"][0]["result"]=7;
    CHECK(!city.restore(bad)&&YAML::Dump(city.save())==saved);
    bad=city.save();
    bad["sessions"][1]["session"]=100;
    CHECK(!city.restore(bad)&&YAML::Dump(city.save())==saved);
    bad=city.save();
    bad["sessions"][0]["fee"]=0;
    Service tampered;
    CHECK(tampered.restore(bad)&&!tampered.valid_for(ledger,character,interior));
    CHECK(city.publish({9,Kind::casino,address,4,3,true}));
    CHECK(city.plan_service(reconnect,scene,{9,103,4,3},11,1,ledger,gold-3));
    CHECK(city.view(9,22)->distinct_faces==2);
}
