#pragma once

#include "gamekit/instance/instance.hpp"
#include "nautilus/scene_message.hpp"
#include <functional>
#include <map>
#include <optional>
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
    uint64_t target; // 左机关 1、右机关 2、首领 3，完成后为 0。
    bool operator==(const ChallengeView&)const=default;
};

class Service {
public:
    // 宿主逐次核验当前副本绑定与队籍。重连不改变入场名单和挑战代次。
    std::optional<ChallengeView> enter(const InstanceBinding&,const Party&,bool eligible=true);
    std::optional<ChallengeView> view(const InstanceBinding&,const Party&)const;
    // 只接收场景已确认的机关或首领事实，编号在同队同代内唯一。
    bool advance_challenge(const InstanceBinding&,const Party&,uint64_t generation,uint64_t target,uint64_t fact_id);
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
        std::vector<uint64_t> facts;
        ChallengeView view()const;
    };
    using Key=std::pair<uint64_t,uint64_t>; // 实例、队伍
    std::map<Key,Run> runs_;
};

} // namespace nautilus::business::expedition::dungeons
