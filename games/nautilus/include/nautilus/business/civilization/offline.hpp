#pragma once

#include "gamekit/production/recipe.hpp"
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

struct Completion {
    uint64_t job;
    // 原料已在排产时扣除，完工时列明成本，禁止再次扣料。
    gamekit::production::Ingredient input,output;
    bool operator==(const Completion&)const=default;
};

struct Shift {
    uint64_t facility,period,agent,work_ms; // agent 为零表示由重连补算。
    std::vector<Completion> completed;
    bool operator==(const Shift&)const=default;
};

struct OfflineReport {
    Interval interval;
    std::vector<uint64_t> pending_jobs; // 交接时可领取的作业编号，领取资格仍由生产队列复核。
    uint64_t work_ms=0,energy=0,freight=0;
    std::vector<Delegation> delegations{}; // 查询时尚在期限内的委托，不代替逐项权限判定。
    std::vector<Shift> shifts{};
    bool operator==(const OfflineReport&)const=default;
};

class Service {
public:
    // 角色离线区间使用宿主毫秒时钟。重复下线不能覆盖尚未交接的起点。
    bool disconnect(uint64_t character,uint64_t now_ms);
    std::optional<Interval> plan_catch_up(uint64_t character,uint64_t now_ms)const;
    // 同一设施的同一班次只能核销一次，代管与重连使用同一份记录。
    bool record(const Interval&,Shift);
    bool handoff(const Interval&,std::vector<uint64_t> pending_jobs={});
    // 宿主传入本人角色和玩家编号，代管清单仅限该玩家发出的委托。
    std::optional<OfflineReport> report(uint64_t character,uint64_t owner,uint64_t now_ms)const;
    std::vector<Delegation> active_delegations(uint64_t owner,uint64_t now_ms)const;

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
