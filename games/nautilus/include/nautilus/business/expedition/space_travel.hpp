#pragma once

#include "gamekit/reservation/reservation.hpp"
#include "nautilus/business/expedition/vehicles.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include <compare>

namespace nautilus::business::expedition::space_travel {

struct Leg {
    uint64_t id;
    InstanceAddress from,to;
    int64_t cost;
    uint32_t risk;
    bool open,wormhole;
    bool operator==(const Leg&)const=default;
};

struct RouteView {
    vehicles::VehicleView ship;
    InstanceAddress destination;
    uint64_t berth,chart_revision,route_revision;
    int64_t cost;
    uint32_t risk; // 0–100，整趟取沿途最高风险等级。
    std::vector<Leg> itinerary;
    bool operator==(const RouteView&)const=default;
};

class Service {
public:
    // 航段单向。宿主确认两端挂载后发布，临时虫洞关闭也会使旧计划失效。
    bool set_route(uint64_t id,InstanceAddress from,InstanceAddress to,int64_t cost,uint32_t risk,
                   bool open=true,bool wormhole=false);
    bool remove_route(uint64_t id);
    bool references(InstanceAddress address)const;
    // 合并时仅改接普通航段。占用中的泊位和无法保留的自环须先处理。
    std::optional<std::vector<uint64_t>> redirect_routes(InstanceAddress from,InstanceAddress to);
    uint64_t revision()const noexcept{return revision_;}
    bool direct_route(InstanceAddress from,InstanceAddress to)const;
    void undock(uint64_t ship);
    std::optional<RouteView> plan_voyage(const WorldDirectory&,const vehicles::VehicleView&,
        InstanceAddress destination,uint64_t berth,uint64_t chart_revision)const;
    // 中途节点是导航目标。宿主在候选副本确认终点泊位，与 M07、M02 的整船交接一起发布。
    bool commit(const WorldDirectory&,const vehicles::VehicleView& current,const RouteView&,size_t cargo_capacity);
    bool valid_for(const WorldDirectory&,const vehicles::Service&)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);
private:
    struct Berth {
        uint64_t universe,instance,id;
        auto operator<=>(const Berth&)const=default;
    };
    bool dock(Berth berth,uint64_t ship);
    std::map<Berth,gamekit::reservation::ReservationPool> berths_;
    std::map<uint64_t,Leg> routes_;
    uint64_t revision_=0;
};

} // namespace nautilus::business::expedition::space_travel
