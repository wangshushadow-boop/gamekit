#pragma once

#include "gamekit/faction/faction.hpp"
#include "nautilus/business/community/social.hpp"
#include <optional>
#include <set>

namespace nautilus::business::community::diplomacy {

using gamekit::faction::Relation;
using gamekit::organization::OrganizationManager;

enum class Term { trade, alliance, truce, war, peace };

// 宿主收齐本次条款的会长同意后提交。宣战只需发起方，停战使用绝对到期刻度。
struct Treaty {
    uint64_t first,second;
    Term term;
    uint64_t expires_at,revision;
    social::MembershipView proposer,partner{};
};

struct RelationView {
    Relation relation=Relation::neutral,base=Relation::neutral;
    uint64_t revision=1,expires_at=0,declared_by=0;
    bool trade=false;
    bool operator==(const RelationView&)const=default;
};

struct Change {
    uint64_t first,second,tick;
    RelationView before,after;
};

struct ControlResult {
    uint64_t planet,post,round,guild;
};

class Service {
public:
    uint64_t now()const noexcept{return now_;}
    RelationView relation_view(uint64_t first,uint64_t second)const;
    std::optional<Change> plan_treaty(const WorldDirectory&,const social::Service&,
        const OrganizationManager&,const Treaty&)const;
    bool sign(const WorldDirectory&,const social::Service&,const OrganizationManager&,
        const Treaty&,std::vector<Change>* changes=nullptr);
    bool advance(uint64_t tick,std::vector<Change>* changes=nullptr);

    // 宿主只转交已确认的据点终局。个人或小队获胜时 guild 为零。
    bool apply_control(const WorldDirectory&,const OrganizationManager&,ControlResult);
    uint64_t influence(const WorldDirectory&,uint64_t universe,uint64_t guild)const;
    bool references_planet(uint64_t planet)const;

    YAML::Node save()const;
    bool restore(const YAML::Node&);
    bool valid_for(const WorldDirectory&,const OrganizationManager&)const;

private:
    using Pair=std::pair<uint64_t,uint64_t>;
    struct Agreement {
        // 每对公会独立维护双向关系，新公会加入时无需重建已有关系表。
        gamekit::faction::FactionRelations relations{{"a","b"}};
        uint64_t revision=1,declared_by=0;
        bool trade=false;
        RelationView view()const;
    };
    std::optional<Agreement> prepare(const WorldDirectory&,const social::Service&,
        const OrganizationManager&,const Treaty&)const;
    uint64_t now_=0;
    std::map<Pair,Agreement> agreements_;
    std::set<std::pair<uint64_t,Pair>> expirations_;
    struct Control {uint64_t round,guild;};
    std::map<Pair,Control> controls_;
};

} // namespace nautilus::business::community::diplomacy
