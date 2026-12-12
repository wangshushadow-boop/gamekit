#pragma once
#include "gamekit/actor/runtime.hpp"
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gamekit::actor {
// 连续存储保持宿主指定的顺序。结构变化后按 ID 重新取得引用和槽位。
template<class Row=Runtime>
class Registry {
    static_assert(std::derived_from<Row,Runtime>);
    static_assert(std::is_const_v<decltype(Row::id)>);
    static_assert(!std::is_move_assignable_v<Row>&&!std::is_copy_assignable_v<Row>);
    static_assert(std::is_nothrow_move_constructible_v<Row>);
    using Index=std::unordered_map<ActorId,std::size_t>;

public:
    using Snapshot=std::vector<Row>;

    std::size_t size() const noexcept {return rows_.size();}
    Row& operator[](std::size_t i) noexcept {return rows_[i];}
    const Row& operator[](std::size_t i) const noexcept {return rows_[i];}
    auto begin() noexcept {return rows_.begin();}
    auto end() noexcept {return rows_.end();}
    auto begin() const noexcept {return rows_.begin();}
    auto end() const noexcept {return rows_.end();}

    std::optional<std::size_t> index_of(ActorId id) const noexcept {
        const auto it=indices_.find(id);
        if(it==indices_.end())return {};
        return it->second;
    }
    Row* find(ActorId id) noexcept {
        const auto i=index_of(id);
        return i?&rows_[*i]:nullptr;
    }
    const Row* find(ActorId id) const noexcept {
        const auto i=index_of(id);
        return i?&rows_[*i]:nullptr;
    }
    Row* find_by_session(uint64_t session) noexcept {
        const auto i=session_index(session);
        return i?&rows_[*i]:nullptr;
    }
    const Row* find_by_session(uint64_t session) const noexcept {
        const auto i=session_index(session);
        return i?&rows_[*i]:nullptr;
    }

    [[nodiscard]] bool acquire(ActorId id,uint64_t player,uint64_t session) noexcept {
        auto* row=find(id);
        const ControllerBinding next{ControllerKind::player,player,session};
        if(!row||row->player_controlled()||!can_bind(next))return false;
        row->binding_=next;
        return true;
    }
    [[nodiscard]] bool release(ActorId id,uint64_t session,ControllerKind next) noexcept {
        auto* row=find(id);
        if(!row||!session||row->controller().session!=session)return false;
        return set_unowned(*row,next);
    }
    [[nodiscard]] bool assign(ActorId id,ControllerKind kind) noexcept {
        auto* row=find(id);
        return row&&!row->player_controlled()&&set_unowned(*row,kind);
    }

    [[nodiscard]] bool append(Row&& actor){
        return insert(size(),std::move(actor));
    }
    [[nodiscard]] bool insert(std::size_t index,Row&& actor){
        if(index>size()||!actor.id||!can_bind(actor.controller()))return false;
        const auto [entry,inserted]=indices_.emplace(actor.id,index);
        if(!inserted)return false;
        try{rows_.push_back(std::move(actor));}
        catch(...){indices_.erase(entry);throw;}
        if(index==size()-1)return true;

        // 扩容成功后仅执行无异常移动，受影响的槽位随行一起更新。
        Row incoming(std::move(rows_.back()));
        for(std::size_t i=size()-1;i>index;--i)move_row(i-1,i);
        publish(index,std::move(incoming));
        return true;
    }
    [[nodiscard]] bool replace(std::size_t index,Row&& actor){
        if(index>=size()||!actor.id)return false;
        auto* current=std::addressof(rows_[index]);
        if(current==std::addressof(actor))return true;
        if(!can_bind(actor.controller(),current))return false;
        const auto old=rows_[index].id;
        if(old!=actor.id){
            if(indices_.contains(actor.id))return false;
            // 复用原索引节点，换号时不改变其他行的槽位。
            auto node=indices_.extract(old);
            node.key()=actor.id;
            indices_.insert(std::move(node));
        }
        publish(index,std::move(actor));
        return true;
    }
    [[nodiscard]] bool erase(ActorId id) noexcept {
        const auto it=indices_.find(id);
        if(it==indices_.end())return false;
        const auto index=it->second;
        indices_.erase(it);
        for(std::size_t i=index;i+1<size();++i)move_row(i+1,i);
        rows_.pop_back();
        return true;
    }

    Snapshot capture() const requires std::copy_constructible<Row> {return rows_;}

    // 宿主可直接解码独占组件。候选行全部通过校验后才同时发布数据和索引。
    [[nodiscard]] bool restore(Snapshot next){
        Index index;
        index.reserve(next.size());
        std::unordered_set<uint64_t> players,sessions;
        for(std::size_t i=0;i<next.size();++i){
            const auto& row=next[i];
            const auto& c=row.controller();
            if(!row.id||!c.valid()||!index.emplace(row.id,i).second)return false;
            if(row.player_controlled()&&(!players.insert(c.player_id).second||!sessions.insert(c.session).second))
                return false;
        }
        rows_.swap(next);
        indices_.swap(index);
        return true;
    }

private:
    std::optional<std::size_t> session_index(uint64_t session) const noexcept {
        if(!session)return {};
        for(std::size_t i=0;i<size();++i)
            if(rows_[i].controller().session==session)return i;
        return {};
    }
    bool can_bind(const ControllerBinding& next,const Row* replaced=nullptr) const noexcept {
        if(!next.valid())return false;
        if(next.kind!=ControllerKind::player)return true;
        for(const auto& row:rows_){
            if(std::addressof(row)==replaced)continue;
            const auto& other=row.controller();
            if(next.player_id==other.player_id||next.session==other.session)return false;
        }
        return true;
    }
    static bool set_unowned(Runtime& row,ControllerKind kind) noexcept {
        const ControllerBinding next{kind};
        if(!next.valid())return false;
        row.binding_=next;
        return true;
    }

    // 只读编号禁止整行赋值，原位重建不移动其他槽位。
    void publish(std::size_t index,Row&& next) noexcept {
        auto* slot=std::addressof(rows_[index]);
        std::destroy_at(slot);
        std::construct_at(slot,std::move(next));
    }
    void move_row(std::size_t from,std::size_t to) noexcept {
        publish(to,std::move(rows_[from]));
        indices_.at(rows_[to].id)=to;
    }

    Snapshot rows_;
    Index indices_;
};
}
