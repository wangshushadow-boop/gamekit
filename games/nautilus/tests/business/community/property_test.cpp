#include "nautilus/business/community/property.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::community;
using namespace nautilus::business::community::property;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory world;
    CHECK(world.add(UniverseRecord{1,1}));
    for(uint64_t i=1;i<=3;++i)CHECK(world.add(PlayerRecord{i,std::to_string(i)}));
    for(uint64_t i=10;i<=13;++i)
        CHECK(world.add(PlanetRecord{i,1,1,i==13})&&world.place_planet(i,{1}));
    gamekit::organization::OrganizationManager guilds(organization_rules(argv[1]));
    social::Service social;
    diplomacy::Service diplomacy;
    Service service;
    const Context context{world,social,guilds,diplomacy};
    auto check=[&](uint64_t player,uint64_t planet,Action action,uint64_t principal=0){
        return service.evaluate_access(context,{player,planet,action,principal});
    };
    auto buy=[&](uint64_t player,uint64_t planet){
        return service.purchase(world,context,check(player,planet,Action::purchase));
    };
    CHECK(!buy(4,10)&&!buy(1,13)&&!buy(1,14));
    CHECK(check(1,13,Action::land).allowed&&!check(1,13,Action::attack).allowed);
    const auto losing=check(2,10,Action::purchase);
    CHECK(losing.allowed&&buy(1,10)&&!service.purchase(world,context,losing)&&!buy(2,10));
    CHECK(world.set_home(1,10)&&buy(1,11)&&buy(2,12)&&world.home(1)==10&&world.owned_count(1)==2);
    CHECK(check(1,10,Action::defend).allowed&&!check(1,10,static_cast<Action>(99)).allowed);
    CHECK(!check(3,10,Action::land).allowed&&!check(3,10,Action::terraform,1).allowed);
    CHECK(!service.delegate(world,2,10,3,Action::land,true));
    CHECK(!service.delegate(world,1,10,3,Action::attack,true));
    CHECK(service.delegate(world,1,10,3,Action::land,true));
    auto visit=check(3,10,Action::land);
    CHECK(service.revalidate(context,visit)&&!check(3,10,Action::build).allowed);
    CHECK(service.delegate(world,1,10,3,Action::terraform,true)&&!service.revalidate(context,visit));
    CHECK(service.delegate(world,1,10,3,Action::land,false)&&!check(3,10,Action::land).allowed);
    CHECK(check(3,10,Action::terraform,1).allowed&&!check(3,10,Action::terraform,2).allowed);

    auto safety=[&](bool enable,uint64_t wait,bool combat=false){
        return service.declare_safety(world,1,10,enable,diplomacy.now(),wait,combat);
    };
    CHECK(!safety(true,0,true)&&!service.declare_safety(world,2,10,true,0,2,false));
    CHECK(safety(true,2)&&!safety(true,0)&&!safety(false,0));
    CHECK(diplomacy.advance(1));
    auto attack=check(2,10,Action::attack);
    CHECK(attack.allowed&&check(1,12,Action::attack).allowed);
    CHECK(diplomacy.advance(2)&&!service.revalidate(context,attack));
    for(auto action:{Action::attack,Action::damage,Action::collision}){
        CHECK(check(2,10,action).reason==Reason::protected_target&&check(2,11,action).allowed);
        CHECK(check(1,12,action,3).reason==Reason::protected_attacker);
        CHECK(check(3,12,action,1).reason==Reason::protected_attacker);
    }
    CHECK(check(3,10,Action::terraform,1).allowed&&safety(false,3));
    CHECK(diplomacy.advance(4)&&!check(1,12,Action::attack).allowed);
    const auto saved=YAML::Dump(service.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.valid_for(world));
    CHECK(restored.references(3)&&restored.references_planet(10));
    CHECK(!restored.evaluate_access(context,{2,10,Action::damage}).allowed);
    CHECK(diplomacy.advance(5)&&restored.evaluate_access(context,{2,10,Action::damage}).allowed);
    CHECK(check(1,12,Action::attack).allowed&&!safety(true,UINT64_MAX));
    CHECK(safety(true,0)&&!check(2,10,Action::damage).allowed&&safety(false,0));
    auto bad=YAML::Load(saved);
    bad["declarations"].push_back(bad["declarations"][0]);
    CHECK(!restored.restore(bad));
    bad=YAML::Load(saved);
    bad["policies"][0]["grants"][0][1]=16;
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);

    using gamekit::organization::Error;
    CHECK(guilds.create(11,1)==Error::none&&guilds.create(22,2)==Error::none);
    attack=check(1,12,Action::attack);
    CHECK(social.organization_changed()&&!service.revalidate(context,attack));
    const auto first=social.membership_view(1,guilds),second=social.membership_view(2,guilds);
    CHECK(diplomacy.sign(world,social,guilds,{11,22,diplomacy::Term::truce,8,1,first,second}));
    CHECK(check(1,12,Action::damage).reason==Reason::truce);
    CHECK(check(3,12,Action::attack,1).reason==Reason::truce);
    CHECK(diplomacy.advance(8)&&check(1,12,Action::attack).allowed);
    CHECK(social.create_party(world,1)&&social.invite(world,1,2)&&social.join(2,1));
    CHECK(check(2,10,Action::attack).reason==Reason::friendly);
    CHECK(world.transfer_planet(10,1,2)&&!restored.valid_for(world));
    CHECK(!restored.evaluate_access(context,{3,10,Action::terraform}).allowed);
    restored.forget_planet(10);
    CHECK(restored.valid_for(world)&&!restored.references(3)&&!restored.references_planet(10));
    CHECK(world.add(PlanetRecord{14,1,1})&&world.place_planet(14,{1}));
    const auto expired=restored.evaluate_access(context,{3,14,Action::purchase});
    CHECK(expired.allowed&&diplomacy.advance(expired.expires_at));
    CHECK(!restored.purchase(world,context,expired)&&!world.owner(14));
}
