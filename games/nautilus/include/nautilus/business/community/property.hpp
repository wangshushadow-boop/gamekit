#pragma once

#include "gamekit/access_control/access_control.hpp"
#include "nautilus/business/community/diplomacy.hpp"
#include <optional>
#include <vector>

namespace nautilus::business::community::property {

struct Context {
    const WorldDirectory& directory;
    const social::Service& social;
    const gamekit::organization::OrganizationManager& organizations;
    const diplomacy::Service& diplomacy;
};

enum class Action { purchase,land,build,terraform,attack,damage,collision,defend };
enum class Reason { none,invalid,unavailable,unauthorized,protected_target,protected_attacker,friendly,truce };

// principal 由宿主从实际委托关系取得。它只能进一步限制行动，不能替代行动人授权。
struct Request {
    uint64_t actor,planet;
    Action action;
    uint64_t principal=0;
    bool operator==(const Request&)const=default;
};

struct AccessDecision {
    Request request;
    bool allowed=false;
    Reason reason=Reason::invalid;
    uint64_t directory_revision=0,revision=0,membership_revision=0;
    uint64_t relation_revision=0,principal_relation_revision=0,expires_at=0;
    bool operator==(const AccessDecision&)const=default;
};

class Service {
public:
    AccessDecision evaluate_access(const Context&,Request)const;
    bool revalidate(const Context&,const AccessDecision&)const;
    // 宿主在同一步内将核准结果提交给候选目录，与付款一并发布。
    bool purchase(WorldDirectory&,const Context&,const AccessDecision&)const;
    bool delegate(const WorldDirectory&,uint64_t owner,uint64_t planet,uint64_t agent,Action,bool grant);
    std::vector<uint64_t> delegates(uint64_t owner,uint64_t planet)const{
        std::vector<uint64_t> guests;
        const auto* policy=access_.policy(planet);
        if(policy&&policy->owner==owner)
            for(const auto& [player,rights]:policy->grants)guests.push_back(player);
        return guests;
    }
    bool declare_safety(const WorldDirectory&,uint64_t owner,uint64_t planet,bool enable,
                        uint64_t now,uint64_t wait_ticks,bool in_combat);
    void forget_planet(uint64_t planet);
    bool has_delegations(uint64_t planet)const{return access_.policy(planet)!=nullptr;}
    struct Declaration {
        uint64_t owner,effective_at;
        bool enable;
        bool active(uint64_t now)const{return (now>=effective_at)==enable;}
    };
    std::optional<Declaration> declaration(uint64_t planet)const{
        const auto it=declarations_.find(planet);
        if(it==declarations_.end())return {};
        return it->second;
    }
    bool protected_planet(uint64_t planet,uint64_t now)const{
        const auto item=declaration(planet);
        return item&&item->active(now);
    }
    bool references(uint64_t player)const;
    bool references_planet(uint64_t planet)const;
    bool valid_for(const WorldDirectory&)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    uint64_t revision_=1;
    std::map<uint64_t,Declaration> declarations_;
    // 登陆、建设、改造与防守分开授权，管理位仅归星主。
    static constexpr uint32_t land=1,build=2,terraform=4,defend=8,manage=16;
    static constexpr uint32_t grantable=land|build|terraform|defend;
    static uint32_t permission(Action);
    gamekit::access_control::AccessControl access_{{grantable|manage,0,grantable,manage,SIZE_MAX}};
};

} // namespace nautilus::business::community::property
