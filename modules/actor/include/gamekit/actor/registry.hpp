#pragma once
#include "gamekit/actor/runtime.hpp"
#include <unordered_map>
#include <cstddef>
#include <optional>
#include <vector>
#include <stdexcept>
#include <utility>
#include <type_traits>
namespace gamekit::actor {
// 连续数组用于固定步遍历，ID 索引用于跨帧命令和目标查询。
// 数组下标只在当前帧有效。持久角色重生保留实体编号，场景生成的替代个体使用新编号。
template<class Row=Runtime>
class Registry {
    static_assert(std::is_nothrow_move_constructible_v<Row> && std::is_nothrow_move_assignable_v<Row>);
public:
    explicit Registry(size_t count=0);
    Row& operator[](size_t i) noexcept{return rows_[i];}
    const Row& operator[](size_t i) const noexcept{return rows_[i];}
    size_t size() const noexcept{return rows_.size();}
    auto begin() noexcept{return rows_.begin();}
    auto end() noexcept{return rows_.end();}
    auto begin() const noexcept{return rows_.begin();}
    auto end() const noexcept{return rows_.end();}
    void assign_id(size_t index,ActorId id);
    void append(Row actor);
    void insert(Row actor,size_t index);
    void erase(ActorId actor);
    std::optional<size_t> index_of(ActorId id) const noexcept;
private:
    void reindex(size_t first){
        for(size_t i=first;i<rows_.size();++i){
            if(rows_[i].id)indices_.at(rows_[i].id)=i;
        }
    }
    std::vector<Row> rows_;
    std::unordered_map<ActorId,size_t> indices_;
};

template<class Row>
Registry<Row>::Registry(size_t count):rows_(count){}
template<class Row>
void Registry<Row>::assign_id(size_t index,ActorId id){
    auto& actor=rows_.at(index);
    if(!id)throw std::invalid_argument("zero actor id");
    if(actor.id==id)return;
    if(!indices_.emplace(id,index).second)throw std::logic_error("duplicate actor id");
    if(actor.id)indices_.erase(actor.id);
    if constexpr(requires {actor.on_reassign();}){
        static_assert(noexcept(actor.on_reassign()));
        actor.on_reassign();
    }
    actor.id=id;
}
template<class Row>
void Registry<Row>::append(Row actor){insert(std::move(actor),rows_.size());}
template<class Row>
void Registry<Row>::insert(Row actor,size_t index){
    if(index>rows_.size()||!actor.id||indices_.contains(actor.id))throw std::logic_error("invalid actor insertion");
    const auto id=actor.id;
    // 先准备 ID 索引，插入失败时不发布角色。
    indices_.emplace(id,index);
    try{rows_.insert(rows_.begin()+static_cast<std::ptrdiff_t>(index),std::move(actor));}
    catch(...){indices_.erase(id);throw;}
    reindex(index);
}
template<class Row>
void Registry<Row>::erase(ActorId id){
    const auto it=indices_.find(id);
    if(it==indices_.end())throw std::logic_error("unknown actor");
    const auto index=it->second;
    indices_.erase(it);
    rows_.erase(rows_.begin()+static_cast<std::ptrdiff_t>(index));
    reindex(index);
}
template<class Row>
std::optional<size_t> Registry<Row>::index_of(ActorId id) const noexcept{
    const auto it=indices_.find(id);
    return it==indices_.end()?std::nullopt:std::optional<size_t>(it->second);
}
}
