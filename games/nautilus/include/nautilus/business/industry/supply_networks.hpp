#pragma once

#include "nautilus/business/industry/construction.hpp"

namespace nautilus::business::industry::supply_networks {

struct Link {
    uint64_t from,to; // 两端均为本星球的建筑编号，线路双向。
    bool power,water;
    int64_t freight;
    bool operator==(const Link&)const=default;
};

struct NetworkView {
    uint64_t revision=0,period=0;
    std::vector<Link> links;
};

struct Resources {
    int64_t energy=0,water_l=0,freight=0;
    bool operator==(const Resources&)const=default;
};

struct Offer {
    uint64_t facility;
    int64_t generated,storage_capacity;
    int64_t water_l=0; // 本期获准取水量，升。水源格位于该设施所在区域。
    uint32_t water_cell=0;
    bool operator==(const Offer&)const=default;
};

struct Demand {
    uint64_t facility;
    Resources need;
    uint32_t priority=0; // 小者优先，同级按设施编号排序。
    uint64_t origin=0; // 申请运力时必须指定发货设施。
    bool operator==(const Demand&)const=default;
};

struct SupplyView {
    uint64_t network_revision,period,power_zone,water_zone;
    Resources available;
    std::vector<uint64_t> path; // 已预约运力的建筑序列。
    bool operator==(const SupplyView&)const=default;
};

struct Plan {
    uint64_t planet,network_revision,period;
    std::vector<Offer> offers;
    std::vector<Demand> demands;
    std::map<uint32_t,uint64_t> water_revisions;
    std::map<uint64_t,int64_t> stored;
    std::map<uint64_t,SupplyView> allocations;
    bool operator==(const Plan&)const=default;
};

struct Shipment {
    uint64_t id,planet,origin,destination;
    int64_t load;
    uint64_t arrival_tick;
    std::vector<uint64_t> path; // 每段一刻，空路径表示中断待重排。
    bool operator==(const Shipment&)const=default;
};

class Service {
public:
    uint64_t revision(uint64_t planet)const;
    NetworkView network(uint64_t planet)const{
        const auto it=networks_.find(planet);
        if(it==networks_.end())return {};
        const auto& net=it->second;
        return {net.revision,net.period,net.links};
    }
    bool configure(uint64_t planet,uint64_t revision,std::vector<Link>,const construction::Service&);
    std::optional<Plan> plan_supply(uint64_t planet,uint64_t revision,uint64_t period,
        const std::vector<Offer>&,const std::vector<Demand>&,
        const construction::Service&,const terraforming::Service&)const;
    bool commit(const Plan&,const construction::Service&,const terraforming::Service&);
    std::optional<SupplyView> view(uint64_t facility)const;
    // 每设施每期一次领用，余量作废。实物发运须在领用前单独占用预留运力。
    bool consume(uint64_t facility,uint64_t period,Resources);
    std::optional<Shipment> dispatch(uint64_t facility,uint64_t period,int64_t load,uint64_t now);
    std::optional<Shipment> shipment(uint64_t id)const;
    bool cancel(uint64_t id){return shipments_.erase(id)!=0;}
    bool reroute(uint64_t id,uint64_t now);
    std::optional<Shipment> arrive(uint64_t id,uint64_t now);
    bool valid_for(const construction::Service&)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Network {
        uint64_t revision=0,period=0;
        std::vector<Link> links;
        std::map<uint64_t,int64_t> stored;
        std::map<uint64_t,SupplyView> allocations;
    };
    std::map<uint64_t,Network> networks_;
    std::map<uint64_t,Shipment> shipments_;
    uint64_t next_id_=1;
};

} // namespace nautilus::business::industry::supply_networks
