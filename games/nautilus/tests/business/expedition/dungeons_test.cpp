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
    CHECK(!service.accept({},team)&&!service.view(leader,team));
    CHECK(!service.accept(room,{1,{1,1}}));
    CHECK(!service.references(1)&&!service.references_instance(19));
    CHECK(service.accept(room,team)&&service.accept(room,solo)&&!service.accept(room,team));
    CHECK(!service.view(member,solo));
    const auto start=service.view(leader,team),second=service.view(other,solo);
    CHECK(start&&second&&start->generation==1&&start->cleared==0&&!start->completed);
    CHECK(service.assignment(room,team,2)==start&&start->roster_matches);
    CHECK(!service.assignment({2,19},team,2)&&!service.assignment({1,20},team,2));
    CHECK(!service.assignment(room,solo,2));
    CHECK(service.view(member,team)==start&&service.references(2)&&service.references_instance(19));
    const auto gate=start->target_position();
    CHECK(!service.interact(member,team,1,3,gate));
    CHECK(!service.interact(other,team,1,start->target,gate));
    CHECK(!service.interact(member,team,1,start->target,{}));
    CHECK(service.interact(member,team,1,start->target,gate));
    CHECK(service.view(other,solo)==second&&!service.reset(member,team,1));

    // 会话号与角色绑定代次都已更新，仍能续接同队进度。
    const InstanceBinding reconnect{room,4,1,11,13};
    Service restored;
    CHECK(restored.restore(YAML::Load(YAML::Dump(service.save()))));
    const auto seal=restored.view(reconnect,team);
    CHECK(seal&&seal->cleared==1&&seal->target==3&&!seal->completed);
    CHECK(!restored.interact(reconnect,team,1,seal->target,gate));
    CHECK(restored.interact(reconnect,team,1,seal->target,seal->target_position()));
    CHECK(!restored.interact(reconnect,team,1,seal->target,seal->target_position()));
    CHECK(restored.view(member,team)->completed&&restored.view(other,solo)==second);
    int rewards=0;
    auto receive=[&]{++rewards;return true;};
    CHECK(!restored.claim(other,solo,1,receive)&&!restored.claim(member,team,2,receive));
    CHECK(!restored.claim(member,team,1,[]{return false;}));
    CHECK(!restored.view(member,team)->claimed&&restored.claim(member,team,1,receive));
    CHECK(!restored.reset(reconnect,team,1));
    CHECK(restored.restore(YAML::Load(YAML::Dump(restored.save()))));
    CHECK(restored.view(member,team)->claimed&&!restored.claim(member,team,1,receive));
    CHECK(restored.claim(reconnect,team,1,receive)&&rewards==2);
    CHECK(restored.view(reconnect,team)->can_reset);

    // 离队失去本轮资格，新成员必须等队长重新开启。
    const Party changed{1,{1,4}};
    CHECK(!restored.assignment(room,changed,1)->roster_matches&&!restored.assignment(room,changed,4));
    const InstanceBinding replacement{room,5,4,14,14};
    CHECK(!restored.view(member,changed)&&!restored.view(replacement,changed));
    const auto saved=YAML::Dump(restored.save());
    const auto players=[](uint64_t id){return id<=3;};
    const auto dungeon=[&](InstanceAddress address){return address==room;};
    CHECK(restored.valid_for(players,dungeon));
    CHECK(!restored.valid_for(players,[](InstanceAddress){return false;}));
    auto bad=YAML::Load(saved);
    bad[0]["claimed"].push_back(2);
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[1]["claimed"].push_back(3);
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad[0]["cleared"]=3;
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
    const auto fresh=restored.view(replacement,changed);
    CHECK(fresh&&fresh->generation==2&&fresh->cleared==0&&!fresh->completed&&!fresh->claimed);
    CHECK(!restored.claim(reconnect,changed,1,receive));
    CHECK(!restored.interact(replacement,changed,1,fresh->target,fresh->target_position()));
    CHECK(restored.interact(replacement,changed,2,fresh->target,fresh->target_position()));
    CHECK(restored.view(other,solo)==second);
    CHECK(restored.interact(other,solo,1,second->target,second->target_position()));
}
