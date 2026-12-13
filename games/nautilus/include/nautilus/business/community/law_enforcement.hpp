#pragma once

#include "nautilus/business/community/property.hpp"

namespace nautilus::business::community::law_enforcement {

struct Policy {
    uint64_t delay_ticks;
    uint32_t count,level,strength;
    bool operator==(const Policy&)const=default;
};

// 宿主按当地规则独立裁决。金额仅表示处置决定，不在治安域扣款或发奖。
struct Disposition {
    uint32_t wanted=0;
    uint64_t bounty=0,fine=0,jail_ticks=0,compensation=0;
    bool operator==(const Disposition&)const=default;
};

enum class Status { pending,dispatched,closed,settled };

struct IncidentView {
    uint64_t response_id,planet,incident,owner,attacker,principal;
    uint64_t first_invasion_tick,arrival;
    Policy policy;
    Status status=Status::pending;
    Disposition disposition{};
    bool operator==(const IncidentView&)const=default;
};

class Service {
public:
    uint64_t now()const noexcept{return now_;}
    bool advance(uint64_t tick);
    std::optional<IncidentView> report_invasion(const property::Service&,const property::Context&,
        const property::AccessDecision&,uint64_t incident,Policy);
    std::optional<IncidentView> incident_view(uint64_t response_id)const;
    uint64_t next_incident(uint64_t planet)const;
    // 仅在场景完成整批生成后确认。未确认的到期任务重启后仍可领取。
    std::vector<IncidentView> due()const;
    bool confirm_dispatch(uint64_t response_id);
    bool in_combat(uint64_t player)const;
    bool under_attack(uint64_t planet)const;
    bool resolve(uint64_t response_id,Disposition);
    bool settle(uint64_t response_id);
    uint32_t wanted_level(uint64_t player)const;

    bool references(uint64_t player)const;
    bool references_planet(uint64_t planet)const;
    bool valid_for(const WorldDirectory&)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    bool insert(IncidentView);
    uint64_t now_=0;
    std::vector<IncidentView> incidents_; // 响应编号按登记顺序从 1 开始，结案后保留回执。
    std::map<std::pair<uint64_t,uint64_t>,uint64_t> responses_;
    std::set<std::pair<uint64_t,uint64_t>> pending_; // 抵达刻度、响应编号
};

} // namespace nautilus::business::community::law_enforcement
