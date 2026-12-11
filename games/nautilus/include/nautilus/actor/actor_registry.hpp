#pragma once
#include "nautilus/actor/actor_runtime.hpp"
#include <unordered_map>
#include <cstddef>
namespace nautilus {
// 连续数组用于固定步遍历，ID 索引用于跨帧命令和目标查询。
// 外部不保留数组下标作为身份，重生时旧实例 ID 被撤销。
class ActorRegistry {
public:
    explicit ActorRegistry(size_t count=4);
    ActorRuntime& operator[](size_t i) noexcept{return rows_[i];}
    const ActorRuntime& operator[](size_t i) const noexcept{return rows_[i];}
    ActorRuntime& player() noexcept{return rows_.front();}
    const ActorRuntime& player() const noexcept{return rows_.front();}
    size_t size() const noexcept{return rows_.size();}
    auto begin() noexcept{return rows_.begin();}
    auto end() noexcept{return rows_.end();}
    auto begin() const noexcept{return rows_.begin();}
    auto end() const noexcept{return rows_.end();}
    void assign_id(size_t index,ActorId id);
    void append(ActorRuntime actor);
    void insert(ActorRuntime actor,size_t index);
    void erase(ActorId actor);
    std::optional<size_t> index_of(ActorId id) const noexcept;
private:
    std::vector<ActorRuntime> rows_;
    std::unordered_map<ActorId,size_t> indices_;
};
}
