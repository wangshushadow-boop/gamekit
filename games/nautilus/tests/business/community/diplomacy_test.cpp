#include "nautilus/business/community/diplomacy.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community::diplomacy;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory world;
    CHECK(world.add(PlayerRecord{1,"one"})&&world.add(PlayerRecord{2,"two"})&&world.add(PlayerRecord{3,"three"}));
    OrganizationManager guilds(organization_rules(argv[1]));
    using gamekit::organization::Error;
    CHECK(guilds.create(11,1)==Error::none&&guilds.create(22,2)==Error::none);
    CHECK(guilds.invite(1,3)==Error::none&&guilds.accept(3,11)==Error::none);
    business::community::social::Service social;
    Service service;
    CHECK(service.advance(5));
    auto view=[&]{return service.relation_view(22,11);};
    auto treaty=[&](Term term,uint64_t until=0){
        Treaty request{11,22,term,until,view().revision,social.membership_view(1,guilds)};
        if(term!=Term::war)request.partner=social.membership_view(2,guilds);
        return request;
    };
    std::vector<Change> changes;
    auto sign=[&](const Treaty& t){return service.sign(world,social,guilds,t,&changes);};
    auto proposal=treaty(Term::trade);
    const auto plan=service.plan_treaty(world,social,guilds,proposal);
    CHECK(plan&&plan->after.trade&&!view().trade);
    CHECK(social.organization_changed()&&!sign(proposal));
    proposal=treaty(Term::alliance);
    proposal.proposer=social.membership_view(3,guilds);
    CHECK(!sign(proposal));
    proposal=treaty(Term::alliance);
    proposal.partner={};
    CHECK(!sign(proposal)&&view()==RelationView{});
    CHECK(sign(treaty(Term::trade))&&view().trade);
    const auto war=treaty(Term::war);
    CHECK(sign(war)&&!sign(war)&&!view().trade&&view().declared_by==11);
    CHECK(!sign(treaty(Term::trade))&&view().relation==Relation::hostile);
    CHECK(!sign(treaty(Term::truce,5))&&sign(treaty(Term::truce,8)));
    CHECK(view().relation==Relation::neutral&&view().base==Relation::hostile);
    CHECK(sign(treaty(Term::truce,12))&&sign(treaty(Term::alliance)));
    CHECK(view().relation==Relation::neutral&&view().base==Relation::friendly&&view().expires_at==12);
    CHECK(view()==service.relation_view(11,22)&&changes.size()==1&&changes.front().after==view());
    CHECK(service.advance(8,&changes)&&changes.empty()&&view().expires_at==12);

    CHECK(world.add(UniverseRecord{9,1})&&world.add(PlanetRecord{7,1,1})&&world.place_planet(7,{9}));
    auto result=[&](ControlResult control){return service.apply_control(world,guilds,control);};
    CHECK(!result({8,1,1,11})&&!result({7,1,1,33})&&result({7,1,1,11}));
    CHECK(result({7,1,1,11})&&!result({7,1,1,22})&&result({7,1,2,22})&&!result({7,1,1,11}));
    CHECK(service.influence(world,9,11)==0&&service.influence(world,9,22)==1&&!world.owner(7));
    const auto saved=YAML::Dump(service.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.valid_for(world,guilds));
    CHECK(restored.relation_view(11,22)==view()&&restored.influence(world,9,22)==1);
    CHECK(!restored.advance(7)&&restored.advance(20,&changes)&&changes.size()==1);
    CHECK(changes[0].tick==12&&changes[0].before==view()&&changes[0].after.relation==Relation::friendly);
    CHECK(!restored.relation_view(22,11).expires_at&&restored.advance(20,&changes)&&changes.empty());
    CHECK(restored.apply_control(world,guilds,{7,1,3,0})&&!restored.influence(world,9,22));
    CHECK(guilds.disband(2)==Error::none&&!restored.valid_for(world,guilds));
    auto bad=YAML::Load(saved);
    bad["agreements"][0]["expires_at"]=8;
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad["controls"].push_back(bad["controls"][0]);
    CHECK(!service.restore(bad)&&YAML::Dump(service.save())==saved);
}
