#include "nautilus/business/industry/supply_networks.hpp"
#include "../../building_ids.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus;
using namespace nautilus::business::industry;
using namespace nautilus::business::community;
using namespace supply_networks;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto catalog=load_industry_config(argv[1]).construction;
    const property::AccessDecision permit{{1,10,property::Action::build},true,property::Reason::none};
    terraforming::Service terrain;
    construction::Service buildings;
    constexpr auto count=terraforming::columns*terraforming::rows;
    std::vector<double> volumes(count);
    volumes[0]=1;
    CHECK(terrain.create(10,130,std::vector<int32_t>(count,200),volumes));
    const auto site=*terrain.view(10,130);
    const auto build=[&](uint32_t kind,uint32_t cell){
        const auto plan=buildings.plan_build(catalog,site,kind,{cell},cell-8,1,permit);
        CHECK(plan&&buildings.commit(*plan,catalog,site,permit));
        return plan->building.id;
    };
    const auto farm=build(test_buildings::farmland,9);
    const auto warehouse=build(test_buildings::warehouse,11);
    const auto factory=build(test_buildings::furnace,13);
    Service network;
    std::vector<Link> links{{warehouse,farm,true,true,5},{farm,factory,true,false,4}};
    CHECK(!network.configure(9,0,links,buildings));
    CHECK(network.configure(10,0,links,buildings)&&network.revision(10)==1);
    CHECK(!network.configure(10,0,links,buildings));
    const std::vector<Demand> needs{{farm,{4,650,3},2,warehouse},{factory,{5,300,4},1,warehouse}};
    const auto supply=[&](uint64_t period,const std::vector<Offer>& offers){
        return network.plan_supply(10,network.revision(10),period,offers,needs,buildings,terrain);
    };
    CHECK(!supply(1,{{warehouse,7,5,800},{factory,1,0,201}}));
    CHECK(!supply(1,{{warehouse,7,5},{warehouse,1,0}}));
    const auto first=supply(1,{{warehouse,7,5,600}});
    CHECK(first&&!network.view(farm));
    auto fake=*first;
    fake.allocations.at(farm).available.energy=100;
    CHECK(!network.commit(fake,buildings,terrain));
    CHECK(network.commit(*first,buildings,terrain)&&!network.commit(*first,buildings,terrain));
    CHECK((network.view(farm)->available==Resources{2,600,0}));
    CHECK((network.view(factory)->available==Resources{5,0,4}));
    CHECK(!network.consume(farm,1,{3,0,0}));
    CHECK(network.consume(farm,1,{1,200,0})&&!network.consume(farm,1,{1,200,0}));
    const auto cargo=network.dispatch(factory,1,4,10);
    CHECK(cargo&&cargo->arrival_tick==12&&!network.dispatch(factory,1,4,10));
    CHECK(!network.arrive(cargo->id,11));
    const auto second=supply(2,{{warehouse,15,5}});
    CHECK(second&&second->stored.at(warehouse)==5&&!second->allocations.at(factory).available.freight);
    CHECK(network.commit(*second,buildings,terrain));
    const auto third=supply(3,{{warehouse,0,5}});
    CHECK(third&&third->allocations.at(factory).available.energy==5);
    // 断开第二段，旧分配和到货时间均不能再使用。
    links.pop_back();
    CHECK(network.configure(10,1,links,buildings)&&!network.commit(*third,buildings,terrain));
    CHECK(!network.view(factory)&&!network.arrive(cargo->id,12)&&!network.reroute(cargo->id,12));
    CHECK(!supply(2,{{warehouse,15,5}}));
    const auto isolated=supply(3,{{warehouse,0,5}});
    CHECK(isolated&&isolated->allocations.at(factory).available==Resources{});
    CHECK(network.commit(*isolated,buildings,terrain)&&network.view(farm)->available.energy==4);
    links.push_back({warehouse,factory,false,false,4});
    CHECK(network.configure(10,2,links,buildings)&&network.reroute(cargo->id,14));
    const auto saved=YAML::Dump(network.save());
    Service loaded;
    CHECK(loaded.restore(YAML::Load(saved))&&loaded.valid_for(buildings));
    CHECK(!loaded.valid_for(construction::Service{})&&loaded.shipment(cargo->id)==network.shipment(cargo->id));
    auto bad=YAML::Load(saved);
    bad["shipments"][0]["load"]=9;
    CHECK(!loaded.restore(bad)&&YAML::Dump(loaded.save())==saved);
    CHECK(!loaded.arrive(cargo->id,14)&&loaded.arrive(cargo->id,15)&&!loaded.arrive(cargo->id,16));
    CHECK(!loaded.shipment(cargo->id));
}
