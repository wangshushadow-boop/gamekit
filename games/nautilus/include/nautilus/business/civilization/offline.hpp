#pragma once

#include <compare>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace YAML { class Node; }

namespace nautilus::business::civilization::offline {

struct Interval {
    uint64_t character,begin_ms,end_ms,generation;
    bool operator==(const Interval&)const=default;
};

enum class Action : uint32_t { production,repair,trade,storage,disposal };

struct Delegation {
    uint64_t planet,agent;
    Action action;
    uint64_t expires_ms;
    bool operator==(const Delegation&)const=default;
};

struct OfflineReport {
    Interval interval;
    std::vector<uint64_t> pending_jobs; // 交接时可领取的作业编号，领取资格仍由生产队列复核。
    uint64_t work_ms=0,energy=0,freight=0;
    std::vector<Delegation> delegations{}; // 查询时尚在期限内的委托，不代替逐项权限判定。
    bool operator==(const OfflineReport&)const=default;
};

class Service {
public:
    // 角色离线区间使用宿主毫秒时钟。重复下线不能覆盖尚未交接的起点。
    bool disconnect(uint64_t character,uint64_t now_ms);
    std::optional<Interval> plan_catch_up(uint64_t character,uint64_t now_ms)const;
    // 各域沿用自己的进度和回执，宿主在全部成功后连同本次交接一并发布。
    bool handoff(const Interval&,std::vector<uint64_t> pending_jobs={},uint64_t work_ms=0,
                 uint64_t energy=0,uint64_t freight=0);
    // 宿主传入本人角色和玩家编号，代管清单仅限该玩家发出的委托。
    std::optional<OfflineReport> report(uint64_t character,uint64_t owner,uint64_t now_ms)const;

    // 按星主、星球、代管人和操作单独授权。expires_ms 为 0 时撤销该项。
    bool delegate(uint64_t owner,uint64_t planet,uint64_t agent,Action,uint64_t now_ms,uint64_t expires_ms);
    bool allows(uint64_t owner,uint64_t planet,uint64_t agent,Action,uint64_t now_ms,
                bool owner_allowed,bool agent_allowed)const;
    bool has_delegations(uint64_t planet,uint64_t now_ms)const{
        for(const auto& [scope,term]:delegations_)
            if(scope.planet==planet&&now_ms<term.expires_ms)return true;
        return false;
    }
    void forget_character(uint64_t character);
    void forget_player(uint64_t player);
    void forget_planet(uint64_t planet);
    bool valid_for(uint64_t now_ms,const std::function<bool(uint64_t)>& character,
                   const std::function<bool(uint64_t)>& player,const std::function<bool(uint64_t)>& planet)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Checkpoint {
        OfflineReport report;
        bool offline;
    };
    struct Scope {
        uint64_t owner,planet,agent;
        Action action;
        auto operator<=>(const Scope&)const=default;
    };
    struct Term {
        uint64_t begin_ms,expires_ms;
        bool active(uint64_t now_ms)const{return begin_ms<=now_ms&&now_ms<expires_ms;}
    };
    std::map<uint64_t,Checkpoint> checkpoints_;
    std::map<Scope,Term> delegations_;
};

} // namespace nautilus::business::civilization::offline
