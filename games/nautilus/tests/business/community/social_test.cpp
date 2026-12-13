#include "nautilus/business/community/social.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/rules/organizations.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using business::community::social::Service;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    WorldDirectory directory;
    CHECK(directory.add(PlayerRecord{1,"a"})&&directory.add(PlayerRecord{2,"b"}));
    CHECK(directory.add(PlayerRecord{3,"c"})&&directory.add(PlayerRecord{4,"d"}));
    OrganizationManager guilds(organization_rules(argv[1]));
    CHECK(guilds.create(7,2)==gamekit::organization::Error::none);
    Service service;
    CHECK(!service.create_party(directory,99)&&service.create_party(directory,1));
    const auto before=service.membership_view(2,guilds);
    CHECK(!before.party&&before.guild==7&&before.role==leader_role);
    CHECK(!service.invite(directory,1,99)&&service.invite(directory,1,2));
    CHECK(!service.join(2,3)&&service.join(2,1));
    const auto joined=service.membership_view(2,guilds);
    CHECK(joined.party==1&&joined.revision>before.revision&&joined.guild==7);
    CHECK(!service.create_party(directory,2)&&!service.invite(directory,2,3));
    CHECK(service.membership_view(2,guilds)==joined);
    CHECK(service.invite(directory,1,3)&&service.request_friendship(directory,3,1));
    CHECK(service.accept_request(1,3)&&service.are_friends(3,1));
    CHECK(service.block(directory,3,1)&&service.has_blocked(3,1));
    CHECK(!service.are_friends(3,1)&&!service.invite(directory,1,3)&&!service.request_friendship(directory,1,3));
    CHECK(service.unblock(3,1)&&!service.join(3,1)&&service.invite(directory,1,3));
    CHECK(service.request_friendship(directory,1,2)&&service.block(directory,3,2));
    CHECK(!service.adjust_affinity(directory,1,99,5)&&service.adjust_affinity(directory,1,2,-5));

    using enum gamekit::mail::ClaimResult;
    CHECK(!service.deliver(directory,10,99,true)&&service.deliver(directory,10,4,true));
    CHECK(!service.deliver(directory,10,1,true)&&service.references(4));
    CHECK(service.claim(10,1,[](auto,auto){return true;})==rejected);
    CHECK(service.claim(10,4,[](auto,auto){return false;})==failed);
    CHECK(service.inbox(4).at(10)==gamekit::mail::Attachment::pending);
    CHECK(service.claim(10,4,[&](auto id,auto player){
        CHECK(!service.restore(Service{}.save()));
        return id==10&&player==4;
    })==claimed);

    const auto saved=YAML::Dump(service.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&restored.valid_for(directory));
    CHECK(restored.membership_view(2,guilds)==joined);
    CHECK(restored.party_members(1)==std::vector<uint64_t>({1,2}));
    CHECK(restored.claim(10,4,[](auto,auto){return true;})==rejected);
    CHECK(restored.affinity(1,2)==-5&&restored.affinity(2,1)==0);
    CHECK(restored.has_blocked(3,2)&&restored.accept_request(2,1)&&restored.are_friends(1,2));
    CHECK(restored.decline(3,1)&&restored.leave(2));
    const auto left=restored.membership_view(2,guilds);
    CHECK(!left.party&&left.guild==7&&left.role==leader_role&&left.revision>joined.revision);
    CHECK(restored.leave(1)&&restored.party_members(1).empty());
    CHECK(directory.remove_player(4)&&!restored.valid_for(directory));

    auto bad=YAML::Load(saved);
    bad["members"].push_back(bad["members"][0]);
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad["mail"][0]["attachment"]=3;
    CHECK(!service.restore(bad)&&YAML::Dump(service.save())==saved);
}
