#include "nautilus/business/expedition/dungeons.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::expedition::dungeons;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char**){
    CHECK(argc==2);
    const Party team{1,{1,2}},solo{3,{3}};
    const InstanceAddress room{1,19};
    const InstanceBinding leader{room,1,1,11,10},member{room,2,2,12,11},other{room,3,3,13,12};
    Service service;
    CHECK(!service.enter({},team)&&!service.enter(leader,team,false));
    CHECK(!service.enter(member,solo)&&!service.enter(leader,{1,{1,1}}));
    CHECK(!service.references(1)&&!service.references_instance(19));
    const auto start=service.enter(leader,team),second=service.enter(other,solo);
    CHECK(start&&second&&start->generation==1&&start->cleared==0&&!start->completed);
    CHECK(service.enter(member,team)==start&&service.references(2)&&service.references_instance(19));
    CHECK(!service.advance_challenge(member,team,1,3,7));
    CHECK(!service.advance_challenge(other,team,1,start->target,7));
    CHECK(!service.advance_challenge(member,team,1,start->target,0));
    CHECK(service.advance_challenge(member,team,1,start->target,7));
    CHECK(service.view(other,solo)==second&&!service.reset(member,team,1));

    // 会话号与角色绑定代次都已更新，仍能续接同队进度。
    const InstanceBinding reconnect{room,4,1,11,13};
    Service restored;
    CHECK(restored.restore(YAML::Load(YAML::Dump(service.save()))));
    const auto boss=restored.enter(reconnect,team);
    CHECK(boss&&boss->cleared==1&&boss->target==3&&!boss->completed);
    CHECK(!restored.advance_challenge(reconnect,team,1,boss->target,7));
    CHECK(restored.advance_challenge(reconnect,team,1,boss->target,8));
    CHECK(!restored.advance_challenge(reconnect,team,1,boss->target,9));
    CHECK(restored.view(member,team)->completed&&restored.view(other,solo)==second);

    // 离队失去本轮资格，新成员必须等队长重新开启。
    const Party changed{1,{1,4}};
    const InstanceBinding replacement{room,5,4,14,14};
    CHECK(!restored.view(member,changed)&&!restored.enter(replacement,changed));
    const auto saved=YAML::Dump(restored.save());
    const auto players=[](uint64_t id){return id<=3;};
    const auto dungeon=[&](InstanceAddress address){return address==room;};
    CHECK(restored.valid_for(players,dungeon));
    CHECK(!restored.valid_for(players,[](InstanceAddress){return false;}));
    auto bad=YAML::Load(saved);
    bad[0]["facts"][1]=7;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[0]["generation"]=0;
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad.push_back(bad[0]);
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);

    CHECK(restored.reset(reconnect,changed,1)&&!restored.reset(reconnect,changed,1));
    CHECK(!restored.references(2)&&!restored.valid_for(players,dungeon));
    CHECK(restored.restore(YAML::Load(YAML::Dump(restored.save()))));
    const auto fresh=restored.enter(replacement,changed);
    CHECK(fresh&&fresh->generation==2&&fresh->cleared==0&&!fresh->completed);
    CHECK(!restored.advance_challenge(replacement,changed,1,fresh->target,9));
    CHECK(restored.advance_challenge(replacement,changed,2,fresh->target,9));
    CHECK(restored.view(other,solo)==second);
    CHECK(restored.advance_challenge(other,solo,1,second->target,7));
}
