#include "nautilus/business/industry/supply_networks.hpp"
#include "gamekit/energy/energy.hpp"
#include "gamekit/logistics/logistics.hpp"
#include "gamekit/network_graph/network_graph.hpp"
#include <algorithm>
#include <set>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::industry::supply_networks {
namespace {
using namespace gamekit::network_graph;
using Pair=std::pair<uint64_t,uint64_t>;
using Zones=std::map<uint64_t,uint64_t>;

bool valid(Resources r){return r.energy>=0&&r.water_l>=0&&r.freight>=0;}

bool add(int64_t& total,int64_t n){
    if(n<0||n>INT64_MAX-total)return false;
    total+=n;
    return true;
}

bool valid_links(const std::vector<Link>& links){
    std::set<Pair> seen;
    for(const auto& l:links)
        if(!l.from||!l.to||l.from==l.to||l.freight<0||
           !seen.emplace(std::minmax(l.from,l.to)).second)return false;
    return true;
}

Zones zones(const std::vector<Link>& links,bool Link::*enabled){
    std::set<uint64_t> nodes;
    NetworkGraphConfig config;
    for(const auto& link:links)if(link.*enabled){
        nodes.insert(link.from);
        nodes.insert(link.to);
        config.edges.push_back({config.edges.size()+1,link.from,link.to,1,1});
    }
    config.nodes.assign(nodes.begin(),nodes.end());
    NetworkGraph graph;
    Zones result;
    if(graph.apply_config(std::move(config)))
        for(const auto& group:graph.weak_components())for(auto id:group)result[id]=group.front();
    return result;
}

uint64_t zone(const Zones& groups,uint64_t id){
    const auto it=groups.find(id);
    return it==groups.end()?id:it->second;
}

// 运力由线路共享。先重建在途和本期预约，再用剩余容量选路。
struct Routes {
    std::map<Pair,gamekit::logistics::DeliverySchedule> lines;
    explicit Routes(const std::vector<Link>& links){
        for(const auto& l:links)if(l.freight)lines.try_emplace(std::minmax(l.from,l.to),l.freight);
    }

    bool reserve(const std::vector<uint64_t>& path,int64_t load,uint64_t arrival=0){
        if(path.size()<2||load<=0||std::set<uint64_t>(path.begin(),path.end()).size()!=path.size())return false;
        for(size_t i=1;i<path.size();++i){
            const auto it=lines.find(std::minmax(path[i-1],path[i]));
            if(it==lines.end()||it->second.available()<uint64_t(load))return false;
        }
        for(size_t i=1;i<path.size();++i)
            if(!lines.at(std::minmax(path[i-1],path[i])).schedule({path[i-1],path[i],uint64_t(load),arrival}))return false;
        return true;
    }

    bool occupy(uint64_t planet,const std::map<uint64_t,Shipment>& shipments,
                const std::map<uint64_t,SupplyView>& allocations={}){
        for(const auto& [id,s]:shipments)
            if(s.planet==planet&&!s.path.empty()&&!reserve(s.path,s.load,s.arrival_tick))return false;
        for(const auto& [id,v]:allocations)
            if(v.available.freight&&!reserve(v.path,v.available.freight))return false;
        return true;
    }

    std::vector<uint64_t> route(uint64_t from,uint64_t to,int64_t load){
        NetworkGraphConfig config;
        std::set<uint64_t> nodes;
        for(const auto& [ends,line]:lines){
            nodes.insert(ends.first);
            nodes.insert(ends.second);
            config.edges.push_back({config.edges.size()+1,ends.first,ends.second,1,int64_t(line.available())});
        }
        config.nodes.assign(nodes.begin(),nodes.end());
        NetworkGraph graph;
        if(!graph.apply_config(std::move(config)))return {};
        const auto path=graph.shortest_path(from,to,load);
        if(!path||!reserve(path->nodes,load))return {};
        return path->nodes;
    }
};
}

uint64_t Service::revision(uint64_t planet)const{
    const auto it=networks_.find(planet);
    return it==networks_.end()?0:it->second.revision;
}

bool Service::configure(uint64_t planet,uint64_t rev,std::vector<Link> links,const construction::Service& buildings){
    if(!planet||rev!=revision(planet)||rev>=UINT64_MAX-1||!valid_links(links)||
       buildings.buildings(planet).empty())return false;
    for(const auto& l:links){
        const auto a=buildings.view(l.from),b=buildings.view(l.to);
        if(!a||!b||a->planet!=planet||b->planet!=planet)return false;
    }
    auto& net=networks_[planet];
    if(rev&&net.links==links)return true;
    ++net.revision;
    net.links=std::move(links);
    net.allocations.clear();
    Routes routes(net.links);
    for(auto& [id,s]:shipments_)
        if(s.planet==planet&&!s.path.empty()&&!routes.reserve(s.path,s.load,s.arrival_tick)){
            s.path.clear();
            s.arrival_tick=0;
        }
    return true;
}

std::optional<Plan> Service::plan_supply(uint64_t planet,uint64_t rev,uint64_t period,
        const std::vector<Offer>& offers,const std::vector<Demand>& demands,
        const construction::Service& buildings,const terraforming::Service& terrain)const{
    if(!rev||revision(planet)!=rev||!valid_for(buildings))return {};
    const auto& net=networks_.at(planet);
    if(period<=net.period)return {};
    Plan plan{planet,rev,period,offers,demands,{},{},{}};
    const auto power=zones(net.links,&Link::power),water=zones(net.links,&Link::water);
    struct Grid {
        int64_t generated=0;
        gamekit::energy::Storage battery;
        std::map<uint64_t,int64_t> capacities;
        std::vector<uint64_t> facilities;
        std::vector<int64_t> needs;
    };
    std::map<uint64_t,Grid> grids;
    std::map<Pair,int64_t> drawn;
    std::map<uint64_t,int64_t> available;
    plan.stored=net.stored;
    for(const auto& o:offers){
        const auto b=buildings.view(o.facility);
        if(!b||b->planet!=planet||o.water_l<0)return {};
        auto& grid=grids[zone(power,o.facility)];
        if(!grid.capacities.emplace(o.facility,o.storage_capacity).second||
           !add(grid.generated,o.generated)||!add(grid.battery.capacity,o.storage_capacity))return {};
        const auto stored=plan.stored.extract(o.facility);
        if(stored&&(!add(grid.battery.stored,stored.mapped())||stored.mapped()>o.storage_capacity))return {};
        if(!o.water_l)continue;
        const auto region=terrain.view(planet,b->region_id);
        auto& total=drawn[{b->region_id,o.water_cell}];
        if(!region||o.water_cell>=region->volumes_m3.size()||!add(total,o.water_l)||
           total>region->volumes_m3[o.water_cell]*1000.||!add(available[zone(water,o.facility)],o.water_l))return {};
        plan.water_revisions[b->region_id]=region->revision;
    }
    Routes routes(net.links);
    if(!routes.occupy(planet,shipments_))return {};
    auto ordered=demands;
    std::ranges::sort(ordered,[](const Demand& a,const Demand& b){
        return std::tie(a.priority,a.facility)<std::tie(b.priority,b.facility);
    });
    for(const auto& d:ordered){
        const auto b=buildings.view(d.facility);
        if(!b||b->planet!=planet||!valid(d.need)||plan.allocations.contains(d.facility))return {};
        auto& v=plan.allocations[d.facility];
        v={rev,period,zone(power,d.facility),zone(water,d.facility),{},{}};
        auto& grid=grids[v.power_zone];
        grid.facilities.push_back(d.facility);
        grid.needs.push_back(d.need.energy);
        auto& liters=available[v.water_zone];
        v.available.water_l=std::min(liters,d.need.water_l);
        liters-=v.available.water_l;
        if(d.need.freight){
            const auto origin=buildings.view(d.origin);
            if(!origin||origin->planet!=planet||d.origin==d.facility)return {};
            v.path=routes.route(d.origin,d.facility,d.need.freight);
            if(!v.path.empty())v.available.freight=d.need.freight;
        }
    }
    // 分区结算，余额按设施编号回填，断网不会复制储能。
    for(const auto& [id,g]:grids){
        const auto result=gamekit::energy::allocate(g.generated,g.battery,g.needs);
        if(!result)return {};
        for(size_t i=0;i<g.facilities.size();++i)
            plan.allocations.at(g.facilities[i]).available.energy=result->supplied[i];
        auto remaining=result->stored;
        for(auto [facility,capacity]:g.capacities){
            if(!remaining)break;
            if(capacity)remaining-=(plan.stored[facility]=std::min(remaining,capacity));
        }
    }
    return plan;
}

bool Service::commit(const Plan& plan,const construction::Service& buildings,const terraforming::Service& terrain){
    if(plan_supply(plan.planet,plan.network_revision,plan.period,plan.offers,plan.demands,buildings,terrain)!=plan)
        return false;
    auto& net=networks_.at(plan.planet);
    net.period=plan.period;
    net.stored=plan.stored;
    net.allocations=plan.allocations;
    return true;
}

std::optional<SupplyView> Service::view(uint64_t facility)const{
    for(const auto& [planet,net]:networks_)
        if(auto it=net.allocations.find(facility);it!=net.allocations.end())return it->second;
    return {};
}

bool Service::consume(uint64_t facility,uint64_t period,Resources need){
    if(!valid(need)||need==Resources{})return false;
    for(auto& [planet,net]:networks_){
        if(net.period!=period||!net.allocations.contains(facility))continue;
        auto& v=net.allocations.at(facility);
        const auto& a=v.available;
        if(a.energy<need.energy||a.water_l<need.water_l||a.freight<need.freight)return false;
        v.available={};
        v.path.clear();
        return true;
    }
    return false;
}

std::optional<Shipment> Service::dispatch(uint64_t facility,uint64_t period,int64_t load,uint64_t now){
    if(load<=0||next_id_>=UINT64_MAX-1)return {};
    for(auto& [planet,net]:networks_){
        if(net.period!=period||!net.allocations.contains(facility))continue;
        auto& v=net.allocations.at(facility);
        if(load>v.available.freight||v.path.size()-1>UINT64_MAX-now)return {};
        Shipment s{next_id_++,planet,v.path.front(),facility,load,now+(v.path.size()-1),v.path};
        v.available.freight=0;
        v.path.clear();
        shipments_.emplace(s.id,s);
        return s;
    }
    return {};
}

std::optional<Shipment> Service::shipment(uint64_t id)const{
    const auto it=shipments_.find(id);
    if(it==shipments_.end())return {};
    return it->second;
}

bool Service::reroute(uint64_t id,uint64_t now){
    const auto it=shipments_.find(id);
    if(it==shipments_.end()||!it->second.path.empty())return false;
    auto& s=it->second;
    const auto& net=networks_.at(s.planet);
    Routes routes(net.links);
    if(!routes.occupy(s.planet,shipments_,net.allocations))return false;
    auto path=routes.route(s.origin,s.destination,s.load);
    if(path.empty()||path.size()-1>UINT64_MAX-now)return false;
    s.arrival_tick=now+(path.size()-1);
    s.path=std::move(path);
    return true;
}

std::optional<Shipment> Service::arrive(uint64_t id,uint64_t now){
    const auto s=shipment(id);
    if(!s||s->path.empty()||now<s->arrival_tick)return {};
    shipments_.erase(id);
    return s;
}

bool Service::valid_for(const construction::Service& buildings)const{
    for(const auto& [planet,net]:networks_){
        auto local=[&](uint64_t id){const auto b=buildings.view(id);return b&&b->planet==planet;};
        if(buildings.buildings(planet).empty())return false;
        for(const auto& link:net.links)if(!local(link.from)||!local(link.to))return false;
        for(const auto& [id,stored]:net.stored)if(!local(id))return false;
        for(const auto& [id,v]:net.allocations)if(!local(id))return false;
        for(const auto& [id,s]:shipments_)
            if(s.planet==planet&&(!local(s.origin)||!local(s.destination)))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node out;
    out["next_id"]=next_id_;
    out["networks"]=YAML::Node(YAML::NodeType::Sequence);
    out["shipments"]=YAML::Node(YAML::NodeType::Sequence);
    for(const auto& [planet,net]:networks_){
        YAML::Node row;
        row["planet"]=planet;
        row["revision"]=net.revision;
        row["period"]=net.period;
        row["stored"]=net.stored;
        row["links"]=YAML::Node(YAML::NodeType::Sequence);
        row["allocations"]=YAML::Node(YAML::NodeType::Sequence);
        for(const auto& l:net.links){
            YAML::Node link;
            link["from"]=l.from;
            link["to"]=l.to;
            link["power"]=l.power;
            link["water"]=l.water;
            link["freight"]=l.freight;
            row["links"].push_back(link);
        }
        for(const auto& [id,v]:net.allocations){
            YAML::Node a;
            a["facility"]=id;
            a["energy"]=v.available.energy;
            a["water_l"]=v.available.water_l;
            a["freight"]=v.available.freight;
            a["path"]=v.path;
            row["allocations"].push_back(a);
        }
        out["networks"].push_back(row);
    }
    for(const auto& [id,s]:shipments_){
        YAML::Node row;
        row["id"]=id;
        row["planet"]=s.planet;
        row["origin"]=s.origin;
        row["destination"]=s.destination;
        row["load"]=s.load;
        row["arrival_tick"]=s.arrival_tick;
        row["path"]=s.path;
        out["shipments"].push_back(row);
    }
    return out;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=3||!snapshot["networks"].IsSequence()||
           !snapshot["shipments"].IsSequence())return false;
        candidate.next_id_=snapshot["next_id"].as<uint64_t>();
        if(!candidate.next_id_||candidate.next_id_==UINT64_MAX)return false;
        for(const auto& row:snapshot["networks"]){
            if(!row.IsMap()||row.size()!=6||!row["links"].IsSequence()||!row["allocations"].IsSequence()||
               !row["stored"].IsMap())return false;
            const auto planet=row["planet"].as<uint64_t>();
            if(!planet||candidate.networks_.contains(planet))return false;
            auto& net=candidate.networks_[planet];
            net.revision=row["revision"].as<uint64_t>();
            net.period=row["period"].as<uint64_t>();
            if(!net.revision||net.revision==UINT64_MAX)return false;
            for(const auto& l:row["links"]){
                if(!l.IsMap()||l.size()!=5)return false;
                net.links.push_back({l["from"].as<uint64_t>(),l["to"].as<uint64_t>(),l["power"].as<bool>(),
                                     l["water"].as<bool>(),l["freight"].as<int64_t>()});
            }
            if(!valid_links(net.links))return false;
            for(const auto& entry:row["stored"]){
                const auto id=entry.first.as<uint64_t>();
                const auto amount=entry.second.as<int64_t>();
                if(!net.period||!id||amount<=0||!net.stored.emplace(id,amount).second)return false;
            }
            const auto power=zones(net.links,&Link::power),water=zones(net.links,&Link::water);
            for(const auto& a:row["allocations"]){
                if(!a.IsMap()||a.size()!=5||!net.period)return false;
                const auto id=a["facility"].as<uint64_t>();
                const Resources r{a["energy"].as<int64_t>(),a["water_l"].as<int64_t>(),a["freight"].as<int64_t>()};
                SupplyView v{net.revision,net.period,zone(power,id),zone(water,id),r,a["path"].as<std::vector<uint64_t>>()};
                if(!id||!valid(r)||(r.freight==0)!=v.path.empty()||(!v.path.empty()&&v.path.back()!=id)||
                   !net.allocations.emplace(id,v).second)return false;
            }
        }
        for(const auto& row:snapshot["shipments"]){
            if(!row.IsMap()||row.size()!=7)return false;
            Shipment s{row["id"].as<uint64_t>(),row["planet"].as<uint64_t>(),row["origin"].as<uint64_t>(),
                       row["destination"].as<uint64_t>(),row["load"].as<int64_t>(),row["arrival_tick"].as<uint64_t>(),
                       row["path"].as<std::vector<uint64_t>>()};
            if(!s.id||s.id>=candidate.next_id_||!s.origin||!s.destination||s.origin==s.destination||s.load<=0||
               !candidate.networks_.contains(s.planet)||!candidate.networks_.at(s.planet).period||
               (s.path.empty()?s.arrival_tick!=0:s.path.front()!=s.origin||s.path.back()!=s.destination||
               s.arrival_tick<s.path.size()-1)||!candidate.shipments_.emplace(s.id,s).second)return false;
        }
        for(const auto& [planet,net]:candidate.networks_)
            if(!Routes(net.links).occupy(planet,candidate.shipments_,net.allocations))return false;
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::industry::supply_networks
