#pragma once
#include "gamekit/actor/runtime.hpp"
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gamekit::actor {
// 行连续存放。业务可修改组件，身份只在更换整行时改变。
template<class Row=Runtime>
class Registry {
    static_assert(std::derived_from<Row,Runtime>);
    static_assert(std::is_const_v<decltype(Row::id)> && !std::is_move_assignable_v<Row>);
    static_assert(std::is_nothrow_move_constructible_v<Row>);
    using Index=std::unordered_map<ActorId,size_t>;
public:
    using Snapshot=std::vector<Row>;
    Row& operator[](size_t i) noexcept{return rows_[i];}
    const Row& operator[](size_t i) const noexcept{return rows_[i];}
    size_t size() const noexcept{return rows_.size();}
    auto begin() noexcept{return rows_.begin();}
    auto end() noexcept{return rows_.end();}
    auto begin() const noexcept{return rows_.begin();}
    auto end() const noexcept{return rows_.end();}
    std::optional<size_t> index_of(ActorId id) const noexcept{
        const auto it=indices_.find(id);
        if(it==indices_.end())return {};
        return it->second;
    }

    // 绑定变化仅在校验会话和玩家的全表唯一性后提交。
    bool acquire(ActorId id,uint64_t player,uint64_t session) noexcept {
        const auto index=index_of(id);
        if(!index)return false;
        auto& binding=rows_[*index].binding_;
        ControllerBinding next=binding;
        if(!next.acquire(player,session)||!available(next,*index))return false;
        binding=next;
        return true;
    }
    bool release(ActorId id,uint64_t session,ControllerKind next) noexcept {
        const auto index=index_of(id);
        return index&&rows_[*index].binding_.release(session,next);
    }
    bool assign(ActorId id,ControllerKind kind) noexcept {
        const auto index=index_of(id);
        return index&&rows_[*index].binding_.assign(kind);
    }

    Snapshot capture()const requires std::copy_constructible<Row>{return rows_;}
    // 非可复制组件由宿主解码为候选行。索引只从候选重建，绝不接受外部槽位表。
    bool restore(Snapshot next){
        Index index;
        index.reserve(next.size());
        std::unordered_set<uint64_t> players,sessions;
        for(size_t i=0;i<next.size();++i){
            const auto& row=next[i];
            if(!valid(row)||!index.emplace(row.id,i).second)return false;
            const auto& c=row.controller();
            if(row.player_controlled()&&(!players.insert(c.player_id).second||!sessions.insert(c.session).second))
                return false;
        }
        rows_.swap(next);
        indices_.swap(index);
        return true;
    }
    void append(Row actor){insert(std::move(actor),size());}
    void insert(Row actor,size_t index){
        if(index>size()||!admissible(actor,size())||!indices_.emplace(actor.id,index).second)
            throw std::invalid_argument("invalid actor insertion");
        const auto id=actor.id;
        try{rows_.push_back(std::move(actor));}
        catch(...){indices_.erase(id);throw;}
        if(index==size()-1)return;
        // 扩容成功后只做无异常移动。同步更新受影响的槽位。
        Row incoming(std::move(rows_.back()));
        for(size_t i=size()-1;i>index;--i){
            publish(i,std::move(rows_[i-1]));
            indices_.at(rows_[i].id)=i;
        }
        publish(index,std::move(incoming));
    }
    void replace(size_t index,Row actor){
        const auto old=rows_.at(index).id;
        if(!admissible(actor,index))throw std::invalid_argument("invalid actor replacement");
        if(old!=actor.id){
            if(indices_.contains(actor.id))throw std::invalid_argument("duplicate actor id");
            // 重用旧索引节点，换号不增加表大小，不分配新节点。
            auto node=indices_.extract(old);
            node.key()=actor.id;
            indices_.insert(std::move(node));
        }
        publish(index,std::move(actor));
    }
    void erase(ActorId id){
        const auto index=index_of(id);
        if(!index)throw std::logic_error("unknown actor");
        indices_.erase(id);
        for(size_t i=*index;i+1<size();++i){
            publish(i,std::move(rows_[i+1]));
            indices_.at(rows_[i].id)=i;
        }
        rows_.pop_back();
    }
private:
    static bool valid(const Row& row)noexcept{return row.id&&row.controller().valid();}
    bool admissible(const Row& row,size_t ignore)const noexcept{
        return valid(row)&&(!row.player_controlled()||available(row.controller(),ignore));
    }
    bool available(const ControllerBinding& c,size_t ignore)const noexcept{
        for(size_t i=0;i<size();++i){
            if(i==ignore||!rows_[i].player_controlled())continue;
            const auto& other=rows_[i].controller();
            if(c.player_id==other.player_id||c.session==other.session)return false;
        }
        return true;
    }
    // const 编号使行不可赋值。原位重建保持固定步所用的连续存储及其他槽位的地址。
    void publish(size_t index,Row&& next)noexcept{
        auto* slot=std::addressof(rows_[index]);
        std::destroy_at(slot);
        std::construct_at(slot,std::move(next));
    }
    Snapshot rows_;
    Index indices_;
};
}
