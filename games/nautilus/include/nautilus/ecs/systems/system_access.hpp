#pragma once
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/ecs/systems/motion_ports.hpp"
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace nautilus {
// 仅用于系统注册表的编译期校验，位号不写入存档或网络协议。
template<class C>
consteval std::uint32_t actor_component_bit(){
    if constexpr(std::same_as<C,MotionState>)return 1u<<0;
    else if constexpr(std::same_as<C,BehaviorState>)return 1u<<1;
    else if constexpr(std::same_as<C,ReactionState>)return 1u<<2;
    else if constexpr(std::same_as<C,ActionState>)return 1u<<3;
    else if constexpr(std::same_as<C,ActorInputState>)return 1u<<4;
    else if constexpr(std::same_as<C,AbilityRuntime>)return 1u<<5;
    else if constexpr(std::same_as<C,CharacterState>)return 1u<<6;
    else if constexpr(std::same_as<C,AIState>)return 1u<<7;
    else if constexpr(std::same_as<C,ScheduleState>)return 1u<<8;
    else if constexpr(std::same_as<C,SpawnState>)return 1u<<9;
    else if constexpr(std::same_as<C,ActorProfile>)return 1u<<10;
    else static_assert(!std::same_as<C,C>,"Unknown actor component");
}
template<class... C>
inline constexpr std::uint32_t components=(0u|...|actor_component_bit<std::remove_cvref_t<C>>());

struct SystemAccess {
    std::uint32_t reads=0,writes=0;
};

// 同一阶段可共享只读组件。存在写入依赖的系统必须分阶段串行。
constexpr bool valid_system_access(const auto& systems){
    for(std::size_t i=0;i<std::size(systems);++i){
        for(std::size_t j=0;j<i;++j){
            if(systems[i].phase!=systems[j].phase)continue;
            const auto a=systems[i].access,b=systems[j].access;
            if((a.writes&(b.reads|b.writes))||(b.writes&a.reads))return false;
        }
    }
    return true;
}

// 每次固定步复用容量，只交接按值采样的运动参数和本步结果。
class ActorStepExchange {
    enum class State {empty,ready,moving,finished};
    struct Entry {
        ActorMotionFacts facts;
        State state=State::empty;
        bool approaching=false;
    };
    std::vector<Entry> entries_;
    std::uint64_t generation_=0;
    std::size_t remaining_=0;

public:
    class Step {
        friend class ActorStepExchange;
        ActorStepExchange& owner_;
        const ActorWorld& actors_;
        std::optional<std::size_t> selected_;
        std::uint64_t generation_,revision_;

        Step(ActorStepExchange& owner,const ActorWorld& actors,std::optional<std::size_t> selected)
            :owner_(owner),actors_(actors),selected_(selected),
             generation_(owner.generation_),revision_(actors.revision()){}

        Entry& entry(std::size_t index,ActorId id,State expected) const {
            if(owner_.generation_!=generation_||actors_.revision()!=revision_)
                throw std::logic_error("角色固定步已失效");
            if(index>=actors_.size()||(selected_&&index!=*selected_)||actors_[index].id!=id)
                throw std::logic_error("角色与本步槽位不匹配");
            auto& row=owner_.entries_[selected_?0:index];
            if(row.state!=expected)throw std::logic_error("角色运动交接重复或顺序错误");
            return row;
        }
    public:
        void command(std::size_t index,ActorId id,ActorMotionFacts facts) const {
            auto& row=entry(index,id,State::empty);
            row.facts=facts;
            row.state=State::ready;
        }
        ActorMotionFacts input(std::size_t index,ActorId id) const {
            auto& row=entry(index,id,State::ready);
            row.state=State::moving;
            return row.facts;
        }
        void motion(std::size_t index,ActorId id,bool approaching) const {
            auto& row=entry(index,id,State::moving);
            row.approaching=approaching;
            row.state=State::finished;
            --owner_.remaining_;
        }
        bool approaching(std::size_t index,ActorId id) const {
            const auto& row=entry(index,id,State::finished);
            if(owner_.remaining_)throw std::logic_error("本步尚有角色未完成运动");
            return row.approaching;
        }
    };

    Step begin(const ActorWorld& actors,std::optional<std::size_t> selected={}){
        if(selected&&*selected>=actors.size())throw std::out_of_range("角色预测槽位越界");
        // 预测只保留选中角色的一行，入口仍使用其在世界中的真实槽位。
        entries_.assign(selected?1:actors.size(),Entry{});
        remaining_=entries_.size();
        ++generation_;
        return Step(*this,actors,selected);
    }
};
}
