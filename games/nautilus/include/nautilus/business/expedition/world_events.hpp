#pragma once

#include "gamekit/objective/contribution.hpp"
#include "gamekit/world_event/world_event.hpp"
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace YAML { class Node; }
namespace nautilus { class WorldDirectory; }

namespace nautilus::business::expedition::world_events {

enum class Kind : uint64_t { combat=1,healing,rescue,transport,research,objective };
enum class Outcome : uint32_t { ongoing,defeated,escaped,timeout };

struct Plan {
    uint64_t event_id,universe,seed,max_delay,phase_ticks,minimum_credit;
};

struct EventView {
    uint64_t event_id,round,universe,planet,starts_at,phase_ticks,ends_at;
    uint32_t phase; // 等待或已结束为 0，依次为追踪、集结、挑战、应变。
    Outcome outcome;
    std::map<uint64_t,uint64_t> credit;
    std::set<uint64_t> claimed;
    bool operator==(const EventView&)const=default;
};

class Service {
public:
    uint64_t now()const noexcept{return now_;}
    bool advance(uint64_t tick);
    std::optional<EventView> schedule(const WorldDirectory&,const Plan&);
    std::optional<EventView> view(uint64_t event_id,uint64_t round)const;
    std::optional<EventView> latest(uint64_t event_id)const;
    std::vector<EventView> boss_tasks()const;

    // 宿主核验地点、绑定和事实后转交。换队、换线不改变玩家编号与事实编号。
    bool record_contribution(uint64_t event_id,uint64_t round,uint64_t fact_id,uint64_t participant,
                             Kind kind,uint64_t value);
    bool finish(uint64_t event_id,uint64_t round,Outcome);
    std::vector<uint64_t> winners(uint64_t event_id,uint64_t round)const;
    bool claim(uint64_t event_id,uint64_t round,uint64_t player,const std::function<bool(uint64_t)>& deliver);

    bool references(uint64_t player)const;
    bool references_planet(uint64_t planet)const;
    bool valid_for(const WorldDirectory&)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);
private:
    struct Round {
        EventView state;
        uint64_t minimum_credit,closed_at=0;
        gamekit::world_event::WorldEvent clock;
        gamekit::objective::ContributionLedger ledger;
        Round(uint64_t id,uint64_t round,uint64_t universe,uint64_t planet,uint64_t start,
              uint64_t duration,uint64_t minimum);
        void advance(uint64_t tick);
        uint64_t reward(uint64_t player)const;
        bool record(uint64_t fact_id,uint64_t participant,Kind kind,uint64_t value);
    };
    Round* active(uint64_t event_id,uint64_t round);
    const Round* find(uint64_t event_id,uint64_t round)const;
    uint64_t now_=0;
    std::map<uint64_t,std::vector<Round>> events_;
};

} // namespace nautilus::business::expedition::world_events
