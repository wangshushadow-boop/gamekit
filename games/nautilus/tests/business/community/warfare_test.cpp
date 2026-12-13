#include "nautilus/business/community/warfare.hpp"
#include "nautilus/business/simulation/scene_travel.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community;
using namespace nautilus::business::community::warfare;
using property::Action;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    Service service;
    constexpr Target site{10,7,1,21},next{10,7,2,22};
    CHECK(!service.begin(site,{{1},{1}})&&!service.begin(site,{{1,8},{2,8}}));
    CHECK(service.begin(site,{{1,8},{2,8},{3,0,3},{4,0,3}}));
    CHECK(!service.begin(next,{{1},{2}}));
    CHECK(!service.advance_contest({10,7,1,22},{1,1,3}));
    CHECK(!service.advance_contest(site,{1,1,2})&&!service.advance_contest(site,{1,1,5}));
    const auto first=service.advance_contest(site,{1,3,1});
    CHECK(first&&!first->control&&first->losses.size()==1);
    Service restored;
    CHECK(restored.restore(YAML::Load(YAML::Dump(service.save()))));
    CHECK(!restored.advance_contest(site,{1,3,1})&&!restored.advance_contest(site,{1,4,2}));
    CHECK(!restored.advance_contest(site,{2,1,3})&&!restored.advance_contest(site,{2,4,1}));
    CHECK(restored.advance_contest(site,{2,2,3}));
    const auto win=restored.advance_contest(site,{3,2,4});
    CHECK(win&&win->winner==2&&win->control&&win->control->guild==8);
    CHECK(!restored.advance_contest(site,{4,4,2})&&!restored.begin(site,{{2},{3}}));
    CHECK(restored.begin(next,{{2,8},{3}})&&!restored.advance_contest(site,{5,2,3}));
    const auto solo=restored.advance_contest(next,{5,3,2});
    CHECK(solo&&solo->winner==3&&solo->control&&!solo->control->guild&&solo->control->round==2);
    CHECK(restored.references(4)&&restored.references_planet(10)&&!restored.references(9));
    CHECK(service.restore(restored.save())&&service.contests().size()==2);

    WorldDirectory world;
    CHECK(world.add(UniverseRecord{1,1}));
    for(uint64_t id=1;id<=3;++id)CHECK(world.add(PlayerRecord{id,std::to_string(id)}));
    CHECK(world.add(PlanetRecord{11,1,1})&&world.place_planet(11,{1})&&world.own_planet(11,1));
    gamekit::organization::OrganizationManager guilds(organization_rules(argv[1]));
    social::Service social;
    diplomacy::Service diplomacy;
    property::Service property;
    law_enforcement::Service law;
    const property::Context context{world,social,guilds,diplomacy};
    auto permit=[&](uint64_t player,Action action,uint64_t principal=0){
        return property.evaluate_access(context,{player,11,action,principal});
    };
    constexpr Target home{11,8,1,23};
    const auto attack=permit(2,Action::attack,3);
    const auto incident=law.report_invasion(property,context,attack,1,{3,1,1,1});
    CHECK(incident);
    auto invade=[&](auto decision){
        return service.begin_invasion(home,{{2},{1}},property,context,decision,law,incident->response_id);
    };
    CHECK(!invade(permit(2,Action::attack))&&!invade(permit(2,Action::damage,3)));
    CHECK(invade(attack)&&!invade(attack));
    CHECK(!service.advance_contest(home,{6,2,1}));
    auto damage=permit(2,Action::damage,3);
    CHECK(diplomacy.advance(1)&&law.advance(1));
    CHECK(!service.advance_contest(home,{6,2,1},property,context,damage,law));
    damage=permit(2,Action::damage,3);
    business::industry::construction::BuildingView building{42,11,1,130,1,8,0,{9}};
    CHECK(service.record_damage(home,6,building,property,context,damage,law));
    CHECK(!service.record_damage(home,7,building,property,context,damage,law));
    CHECK(!service.advance_contest(home,{6,2,1},property,context,damage,law));
    CHECK(!service.advance_contest(home,{7,2,1},property,context,permit(2,Action::damage),law));
    const auto captured=service.advance_contest(home,{7,2,1},property,context,damage,law);
    CHECK(captured&&captured->winner==2&&captured->rebuild.size()==1&&world.owner(11)==1);
    const auto build=permit(1,Action::build);
    CHECK(!service.confirm_rebuilt(home,building,property,context,build));
    building.id=43;
    CHECK(service.confirm_rebuilt(home,building,property,context,build));
    CHECK(!service.confirm_rebuilt(home,building,property,context,build));
    CHECK(law.resolve(1,{}));
    constexpr Target defense{11,8,2,23};
    const auto second=permit(2,Action::attack);
    CHECK(law.report_invasion(property,context,second,2,{3,1,1,1}));
    CHECK(service.begin_invasion(defense,{{1},{2}},property,context,second,law,2));
    CHECK(!service.advance_contest(defense,{8,1,2},property,context,permit(2,Action::damage),law));
    CHECK(service.advance_contest(defense,{8,1,2},property,context,permit(1,Action::defend),law));
    const auto saved=YAML::Dump(service.save());
    CHECK(restored.restore(YAML::Load(saved))&&YAML::Dump(restored.save())==saved);
    auto bad=YAML::Load(saved);
    bad["contests"][0]["losses"][1]["fact_id"]=1;
    CHECK(!restored.restore(bad)&&restored.contest_view(11,8)->winner==1);
    bad=YAML::Load(saved);
    bad["contests"][3]["response_id"]=1;
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);
}
