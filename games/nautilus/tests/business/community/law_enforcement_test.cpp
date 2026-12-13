#include "nautilus/business/community/law_enforcement.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community;
using namespace nautilus::business::community::law_enforcement;
using property::Action;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory world;
    CHECK(world.add(UniverseRecord{1,1}));
    for(uint64_t i=1;i<=3;++i)CHECK(world.add(PlayerRecord{i,std::to_string(i)}));
    gamekit::organization::OrganizationManager guilds(organization_rules(argv[1]));
    social::Service social;
    diplomacy::Service diplomacy;
    property::Service property;
    const property::Context context{world,social,guilds,diplomacy};
    Service law;
    auto advance=[&](uint64_t tick){CHECK(diplomacy.advance(tick)&&law.advance(tick));};
    auto access=[&](uint64_t planet,Action action){
        return property.evaluate_access(context,{2,planet,action,3});
    };
    constexpr Policy normal{5,3,2,4};
    for(uint64_t id:{10,11}){
        CHECK(world.add(PlanetRecord{id,1,1})&&world.place_planet(id,{1}));
        CHECK(!law.report_invasion(property,context,access(id,Action::attack),1,normal));
        CHECK(property.purchase(world,context,property.evaluate_access(context,{1,id,Action::purchase})));
    }
    CHECK(!law.report_invasion(property,context,property.evaluate_access(context,{1,10,Action::land}),1,normal));
    const auto stale=access(10,Action::attack);
    CHECK(property.declare_safety(world,1,10,true,0,0,false));
    CHECK(!law.report_invasion(property,context,stale,1,normal));
    CHECK(!law.report_invasion(property,context,access(10,Action::attack),1,normal));
    CHECK(property.declare_safety(world,1,10,false,0,0,false));
    advance(7);
    const auto attack=access(10,Action::attack);
    CHECK(!law.report_invasion(property,context,attack,0,normal));
    CHECK(!law.report_invasion(property,context,attack,1,{UINT64_MAX,1,1,1}));
    CHECK(!law.report_invasion(property,context,attack,1,{1,0,1,1}));
    CHECK(!law.report_invasion(property,context,attack,1,{1,65,1,1}));
    CHECK(!law.report_invasion(property,context,attack,1,{1,1,101,1}));
    const auto first=law.report_invasion(property,context,attack,1,normal);
    CHECK(first&&first->response_id==1&&first->first_invasion_tick==7&&first->arrival==12);
    CHECK(law.in_combat(1)&&law.in_combat(2)&&law.in_combat(3)&&!law.in_combat(0));
    CHECK(law.references_planet(10)&&law.references(3)&&law.valid_for(world));
    advance(10);
    CHECK(!law.advance(9)&&law.now()==10&&!law.report_invasion(property,context,attack,2,normal));
    CHECK(law.report_invasion(property,context,access(10,Action::damage),1,{20,5,6,8})==first);
    auto other=law.report_invasion(property,context,access(11,Action::attack),1,{1,4,2,3});
    CHECK(other&&other->response_id==2&&other->arrival==11&&law.due().empty());
    CHECK(!law.confirm_dispatch(1)&&!law.confirm_dispatch(0));
    advance(11);
    CHECK(law.due().size()==1&&law.due()[0]==other);
    CHECK(law.resolve(2,{})&&law.due().empty()&&!law.confirm_dispatch(2));
    CHECK(law.under_attack(10)&&!law.under_attack(11));
    CHECK(law.wanted_level(2)==0&&!law.settle(2));
    advance(12);
    auto saved=YAML::Dump(law.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.valid_for(world));
    CHECK(restored.due().size()==1&&restored.due()[0]==first);
    CHECK(restored.report_invasion(property,context,access(10,Action::collision),1,normal)==first);
    CHECK(restored.confirm_dispatch(1)&&!restored.confirm_dispatch(1)&&restored.due().empty());
    CHECK(restored.incident_view(1)->status==Status::dispatched&&!restored.incident_view(3));
    CHECK(restored.in_combat(2)&&!restored.wanted_level(2));
    CHECK(!restored.resolve(1,{0,10}));
    const Disposition verdict{2,10,20,30,40};
    CHECK(restored.resolve(1,verdict)&&!restored.resolve(1,verdict)&&!restored.in_combat(2));
    CHECK(restored.wanted_level(2)==2&&!restored.wanted_level(1));
    CHECK(law.restore(restored.save())&&law.incident_view(1)->disposition==verdict);
    CHECK(law.wanted_level(2)==2&&law.settle(1)&&!law.settle(1)&&!law.wanted_level(2));
    CHECK(law.report_invasion(property,context,access(10,Action::attack),1,normal)->status==Status::settled);
    CHECK(law.due().empty());
    auto bad=YAML::Load(saved);
    bad["incidents"][1]["planet"]=10;
    CHECK(!law.restore(bad));
    bad=YAML::Load(saved);
    bad["incidents"][0]["count"]=0;
    CHECK(!law.restore(bad)&&law.incident_view(1)->status==Status::settled);
    CHECK(law.restore(YAML::Load(saved))&&world.transfer_planet(10,1,3)&&!law.valid_for(world));
}
