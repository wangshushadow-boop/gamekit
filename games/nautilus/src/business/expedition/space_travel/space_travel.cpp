#include "nautilus/business/expedition/space_travel.hpp"
#include "gamekit/network_graph/network_graph.hpp"
#include <algorithm>
#include <set>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::space_travel {

bool Service::set_route(uint64_t id,InstanceAddress from,InstanceAddress to,int64_t cost,uint32_t risk,
                        bool open,bool wormhole){
    if(!id||!from.universe_id||from.universe_id!=to.universe_id||!from.instance_id||!to.instance_id||
       from==to||cost<0||risk>100||revision_>=UINT64_MAX-1)return false;
    const Leg leg{id,from,to,cost,risk,open,wormhole};
    const auto existing=routes_.find(id);
    if(existing!=routes_.end()&&existing->second==leg)return true;
    routes_.insert_or_assign(id,leg);
    ++revision_;
    return true;
}

bool Service::remove_route(uint64_t id){
    if(revision_>=UINT64_MAX-1||!routes_.erase(id))return false;
    ++revision_;
    return true;
}

bool Service::direct_route(InstanceAddress from,InstanceAddress to)const{
    for(const auto& [id,leg]:routes_)if(leg.open&&leg.from==from&&leg.to==to)return true;
    return false;
}

bool Service::references(InstanceAddress address)const{
    for(const auto& [id,leg]:routes_)if(leg.from==address||leg.to==address)return true;
    for(const auto& [key,pool]:berths_)
        if(key.universe==address.universe_id&&key.instance==address.instance_id)return true;
    return false;
}

std::optional<std::vector<uint64_t>> Service::redirect_routes(InstanceAddress from,InstanceAddress to){
    if(!from.universe_id||from.universe_id!=to.universe_id||!from.instance_id||!to.instance_id||from==to)return {};
    for(const auto& [key,pool]:berths_)
        if(key.universe==from.universe_id&&key.instance==from.instance_id)return {};
    std::vector<uint64_t> changed;
    for(const auto& [id,leg]:routes_){
        if(leg.from!=from&&leg.to!=from)continue;
        if(leg.from==to||leg.to==to||leg.wormhole||revision_>=UINT64_MAX-1)return {};
        changed.push_back(id);
    }
    // 全部航段可安置后再改端点，旧航行预览随整张航图失效。
    for(auto id:changed){
        auto& leg=routes_.at(id);
        (leg.from==from?leg.from:leg.to)=to;
    }
    if(!changed.empty())++revision_;
    return changed;
}

std::optional<RouteView> Service::plan_voyage(const WorldDirectory& directory,const vehicles::VehicleView& ship,
    InstanceAddress destination,uint64_t berth,uint64_t chart_revision)const{
    if(!ship.ship||!ship.driver()||!berth||chart_revision!=directory.revision()||ship.address==destination||
       ship.address.universe_id!=destination.universe_id||
       berths_.contains({destination.universe_id,destination.instance_id,berth}))return {};

    // 从当前船位重算，忽略已卸载的中途节点。路径只用于本次预览，不持有场景引用。
    gamekit::network_graph::NetworkGraphConfig config;
    std::set<uint64_t> nodes;
    for(const auto& [id,leg]:routes_){
        if(!leg.open||leg.from.universe_id!=destination.universe_id||
           !directory.valid_address(leg.from)||!directory.valid_address(leg.to))continue;
        nodes.insert(leg.from.instance_id);
        nodes.insert(leg.to.instance_id);
        config.edges.push_back({id,leg.from.instance_id,leg.to.instance_id,leg.cost,1,true});
    }
    config.nodes.assign(nodes.begin(),nodes.end());
    gamekit::network_graph::NetworkGraph graph;
    if(!graph.apply_config(std::move(config)))return {};
    const auto path=graph.shortest_path(ship.address.instance_id,destination.instance_id);
    if(!path)return {};
    RouteView view{ship,destination,berth,chart_revision,revision_,path->cost,0,{}};
    for(const auto id:path->edges){
        const auto& leg=routes_.at(id);
        view.risk=std::max(view.risk,leg.risk);
        view.itinerary.push_back(leg);
    }
    return view;
}

bool Service::dock(Berth berth,uint64_t ship){
    if(!berth.universe||!berth.instance||!berth.id||!ship)return false;
    // 泊位号在实例内唯一，停泊持续至下次离港。预约凭证只在当前候选内使用。
    auto [it,created]=berths_.try_emplace(berth,berth.id,1);
    if(it->second.acquire(ship,UINT64_MAX))return true;
    if(created)berths_.erase(it);
    return false;
}

bool Service::commit(const WorldDirectory& directory,const vehicles::VehicleView& current,
                     const RouteView& plan,size_t cargo_capacity){
    if(current!=plan.ship||current.cargo.size()>cargo_capacity||
       plan_voyage(directory,current,plan.destination,plan.berth,plan.chart_revision)!=plan)return false;
    if(!dock({plan.destination.universe_id,plan.destination.instance_id,plan.berth},current.ship))return false;
    std::erase_if(berths_,[&](const auto& entry){
        return entry.first.instance==current.address.instance_id&&entry.second.capture().active.contains(current.ship);
    });
    return true;
}

void Service::undock(uint64_t ship){
    std::erase_if(berths_,[&](const auto& entry){return entry.second.capture().active.contains(ship);});
}

bool Service::valid_for(const WorldDirectory& directory,const vehicles::Service& fleet)const{
    for(const auto& [id,leg]:routes_)
        if(!directory.valid_address(leg.from)||!directory.valid_address(leg.to))return false;
    for(const auto& [key,pool]:berths_){
        const InstanceAddress address{key.universe,key.instance};
        const auto ship=fleet.view(pool.capture().active.begin()->first);
        if(!ship||ship->address!=address||!directory.valid_address(address))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node state;
    state["revision"]=revision_;
    state["routes"]=YAML::Node(YAML::NodeType::Sequence);
    state["berths"]=YAML::Node(YAML::NodeType::Sequence);
    for(const auto& [id,leg]:routes_){
        YAML::Node row;
        row["id"]=id;
        row["universe_id"]=leg.from.universe_id;
        row["from"]=leg.from.instance_id;
        row["to"]=leg.to.instance_id;
        row["cost"]=leg.cost;
        row["risk"]=leg.risk;
        row["open"]=leg.open;
        row["wormhole"]=leg.wormhole;
        state["routes"].push_back(row);
    }
    for(const auto& [key,pool]:berths_){
        YAML::Node row;
        row["universe_id"]=key.universe;
        row["instance_id"]=key.instance;
        row["berth"]=key.id;
        row["ship"]=pool.capture().active.begin()->first;
        state["berths"].push_back(row);
    }
    return state;
}

bool Service::restore(const YAML::Node& state){
    Service candidate;
    std::set<uint64_t> docked;
    try{
        if(!state.IsMap()||state.size()!=3||!state["routes"].IsSequence()||!state["berths"].IsSequence())return false;
        for(const auto& row:state["routes"]){
            if(!row.IsMap()||row.size()!=8)return false;
            const auto id=row["id"].as<uint64_t>(),universe=row["universe_id"].as<uint64_t>();
            if(candidate.routes_.contains(id)||!candidate.set_route(id,{universe,row["from"].as<uint64_t>()},
               {universe,row["to"].as<uint64_t>()},row["cost"].as<int64_t>(),row["risk"].as<uint32_t>(),
               row["open"].as<bool>(),row["wormhole"].as<bool>()))return false;
        }
        const auto revision=state["revision"].as<uint64_t>();
        if(revision<candidate.revision_||revision==UINT64_MAX)return false;
        candidate.revision_=revision;
        for(const auto& row:state["berths"]){
            if(!row.IsMap()||row.size()!=4)return false;
            const auto ship=row["ship"].as<uint64_t>();
            if(!docked.insert(ship).second||!candidate.dock({row["universe_id"].as<uint64_t>(),
                row["instance_id"].as<uint64_t>(),row["berth"].as<uint64_t>()},ship))return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::space_travel
