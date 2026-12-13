#pragma once

#include "gamekit/instance/instance.hpp"
#include "nautilus/scene_message.hpp"
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace YAML { class Node; }

namespace nautilus::business::expedition::dungeons {

struct Party {
    uint64_t id;
    std::vector<uint64_t> members; // M14 按玩家编号升序提供，队号为队长编号。
};

struct ChallengeView {
    uint64_t party,instance,generation;
    uint32_t cleared;
    bool completed;
    uint64_t target; // 左机关 1、右机关 2、封印核心 3，完成后为 0。
    bool claimed; // 当前玩家本代奖励是否已领取。
    bool roster_matches,can_reset; // 名单是否与接取时一致、队长能否开启下一代。
    static constexpr double reach_m=1.;
    Vec3 target_position()const;
    bool operator==(const ChallengeView&)const=default;
};

class Service {
public:
    // 主城受理时冻结队伍名单。入场、重连只读原有委托。
    bool accept(InstanceAddress dungeon,const Party&);
    std::optional<ChallengeView> assignment(InstanceAddress dungeon,const Party&,uint64_t player)const;
    std::optional<ChallengeView> view(const InstanceBinding&,const Party&)const;
    bool interact(const InstanceBinding&,const Party&,uint64_t generation,uint64_t target,Vec3 position);
    bool claim(const InstanceBinding&,const Party&,uint64_t generation,const std::function<bool()>& deliver);
    bool reset(const InstanceBinding&,const Party&,uint64_t generation);

    bool references(uint64_t player)const;
    bool references_instance(uint64_t instance)const;
    bool valid_for(const std::function<bool(uint64_t)>& valid_player,
                   const std::function<bool(InstanceAddress)>& valid_dungeon)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);
private:
    struct Run {
        uint64_t universe;
        gamekit::instance::Challenge challenge;
        std::vector<uint64_t> members;
        uint64_t mechanism;
        std::set<uint64_t> claimed;
    };
    using Key=std::pair<uint64_t,uint64_t>; // 实例、队伍
    std::map<Key,Run> runs_;
};

} // namespace nautilus::business::expedition::dungeons
