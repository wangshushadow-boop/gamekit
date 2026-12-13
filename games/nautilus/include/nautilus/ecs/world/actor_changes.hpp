#pragma once

#include "nautilus/ecs/world/actor_world.hpp"
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace nautilus {
// 同一实例的一批已批准变更。创建和退场独占该编号，已有行的每种组件最多改一次。
class ActorChanges final {
public:
    explicit ActorChanges(ActorWorld& world):world_(world){}
    void create(ActorRuntime&& actor,ActorRequirements required={});
    void retire(ActorId id);
    void add_input(ActorId id);
    void remove_input(ActorId id);
    void add_ability(ActorId id);
    void remove_ability(ActorId id);

    // 遍历期间保留批次供步末重试。其他拒绝整批丢弃，不改动世界。
    [[nodiscard]] bool flush();

private:
    struct Change {
        std::unique_ptr<ActorRuntime> created;
        bool retired=false;
        // 未指定表示不变，指定空指针表示移除，新组件在排队时准备好。
        std::optional<std::unique_ptr<ActorInputState>> input;
        std::optional<std::unique_ptr<AbilityRuntime>> ability;
    };
    Change& change(ActorId id);
    bool valid() const;

    ActorWorld& world_;
    uint64_t revision_=0;
    bool conflict_=false;
    std::map<ActorId,Change> pending_;
};

// 重生还涉及属性、装备和空间索引。队列只交付编号，生命周期系统负责逐个替换。
class ActorRespawns final {
public:
    explicit ActorRespawns(const ActorWorld& world):world_(world){}
    void request(ActorId id){
        if(ids_.empty())revision_=world_.revision();
        ids_.insert(id);
    }
    void clear() noexcept {ids_.clear();}

    template<class Fn>
    [[nodiscard]] bool flush(Fn&& respawn){
        if(world_.structure_locked())return false;
        if(ids_.empty())return true;
        const auto batch=std::exchange(ids_,{});
        if(world_.revision()!=revision_)return false;
        for(auto id:batch)if(!world_.find(id))return false;
        for(auto id:batch)respawn(id);
        return true;
    }
private:
    const ActorWorld& world_;
    uint64_t revision_=0;
    std::set<ActorId> ids_;
};
}
