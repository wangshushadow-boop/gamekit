#pragma once

#include "nautilus/nautilus_api.h"
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace YAML { class Node; }
namespace nautilus { struct Config; class Planet; }

namespace nautilus::business::expedition::exploration {

std::vector<nautilus_resource> generate_resources(const Planet&,double radius,nautilus_vec3 rock);

struct Observation {
    uint64_t character;
    uint32_t discovery; // 单个 NAUTILUS_FOUND_* 位。
};
struct GatherPlan {
    Observation observation;
    std::string item;
    double regrow_s;
};
// 场景已按实体编号复核距离和方向。交付成功后才能应用冷却与发现。
std::optional<GatherPlan> plan_gather(Observation,double remaining_s,const Config&);

struct Fact {
    uint64_t fact_id,character,planet;
    uint32_t discovery;
    bool operator==(const Fact&)const=default;
};
enum class Scope : uint32_t { personal,party,everyone };
struct DiscoveryView {
    uint64_t first_character;
    std::string name;
    Scope scope;
    bool can_share;
};

class Service {
public:
    // 以天体和图鉴条目定位，换分线或重复勘探仍返回同一角色的原事实。
    std::optional<Fact> survey(uint64_t character,uint64_t planet,uint32_t discovery);
    std::optional<Fact> find(uint64_t character,uint64_t planet,uint32_t discovery)const;
    std::optional<Fact> fact(uint64_t fact_id)const;
    // same_party 由宿主按查询者与首发现者的当前队伍关系提供。
    std::optional<DiscoveryView> view(uint64_t character,uint64_t planet,uint32_t discovery,bool same_party=false)const;
    bool publish(const Fact& first,std::string name,Scope scope);
    bool grant(uint64_t from,uint64_t to,uint64_t planet,uint32_t discovery,bool can_share);
    bool references_character(uint64_t id)const;
    bool references_planet(uint64_t id)const;
    bool valid_for(const std::function<bool(uint64_t)>& valid_character,
                   const std::function<bool(uint64_t)>& valid_planet)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);
private:
    struct Record {
        uint64_t first=0;
        std::string name;
        Scope scope=Scope::personal;
        std::map<uint64_t,uint64_t> observers; // 角色到亲自勘探的事实编号。
        std::map<uint64_t,bool> grants; // 授权只允许查看或转授，不产生勘探事实。
    };
    std::map<std::pair<uint64_t,uint32_t>,Record> records_;
    std::vector<Fact> facts_;
};

} // namespace nautilus::business::expedition::exploration
