#pragma once

#include "gamekit/territory/control.hpp"
#include "nautilus/business/community/law_enforcement.hpp"
#include "nautilus/business/industry/construction.hpp"

namespace nautilus::business::community::warfare {

struct Target {
    uint64_t planet,post,round,instance;
    bool operator==(const Target&)const=default;
};

struct Participant {
    uint64_t player,guild=0,party=0;
    bool operator==(const Participant&)const=default;
};

struct Fact {
    uint64_t fact_id,actor,defeated;
};

struct Rebuild {
    uint64_t fact_id,building;
    uint32_t kind,region_id,cell;
    uint64_t replacement=0;
};

struct ContestView {
    Target target{};
    std::vector<Participant> participants;
    uint64_t response_id=0,owner=0,attacker=0,principal=0;
    std::vector<Fact> losses;
    std::vector<Rebuild> rebuild;
    uint64_t winner=0;
    std::optional<diplomacy::ControlResult> control;
    bool landed=true;
};

class Service {
public:
    // 宿主核准公开争夺区、分线和参战身份，随后按确认顺序提交击败事实。
    bool begin(Target,std::vector<Participant>);
    std::optional<ContestView> advance_contest(Target,Fact);
    bool begin_invasion(Target,std::vector<Participant>,const property::Service&,const property::Context&,
        const property::AccessDecision&,const law_enforcement::Service&,uint64_t response_id,bool landed=true);
    bool land(Target,const std::vector<Participant>&,const property::Service&,const property::Context&,
        const property::AccessDecision&,const law_enforcement::Service&);
    std::optional<ContestView> advance_contest(Target,Fact,const property::Service&,const property::Context&,
        const property::AccessDecision&,const law_enforcement::Service&);

    // 只核对宿主转交的建筑战损和重建事实，不修改建筑与库存。
    bool record_damage(Target,uint64_t fact_id,const industry::construction::BuildingView&,
        const property::Service&,const property::Context&,const property::AccessDecision&,const law_enforcement::Service&);
    bool confirm_rebuilt(Target,const industry::construction::BuildingView&,
        const property::Service&,const property::Context&,const property::AccessDecision&);
    std::optional<ContestView> contest_view(uint64_t planet,uint64_t post)const;
    static bool opposed(const ContestView&,uint64_t player,uint64_t other);
    std::optional<ContestView> active_for(uint64_t player)const;
    bool cancel_invasion(Target);
    std::vector<ContestView> ongoing()const;
    std::vector<ContestView> contests()const;
    bool references(uint64_t player)const;
    bool references_planet(uint64_t planet)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    using Site=std::pair<uint64_t,uint64_t>;
    bool open(ContestView,bool restoring=false);
    ContestView* active(Target);
    bool record(ContestView&,Fact);
    std::map<Site,std::vector<ContestView>> history_;
    std::map<uint64_t,gamekit::territory::ControlManager> controls_;
    std::set<uint64_t> responses_;
};

} // namespace nautilus::business::community::warfare
