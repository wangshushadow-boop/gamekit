#pragma once
#include "gamekit/actor/registry.hpp"
#include "nautilus/ecs/components/actor_runtime.hpp"
#include <concepts>
#include <cstddef>
#include <stdexcept>
#include <type_traits>

namespace nautilus {
// 每个场景只有一份连续角色行和编号索引。跨帧只保存 ActorId，使用时重新查询。
class ActorWorld final : public gamekit::actor::Registry<ActorRuntime> {
public:
    template<class C>
    C* component(ActorId id) noexcept {
        auto* actor=find(id);
        return actor?select<C>(*actor):nullptr;
    }
    template<class C>
    const C* component(ActorId id) const noexcept {
        const auto* actor=find(id);
        return actor?select<C>(*actor):nullptr;
    }

    // 按当前槽位遍历组件交集。遍历期间推迟增删和恢复，原位替换立即结束该行的借用。
    template<class... C,class Fn>
    void each(Fn&& fn){visit<false,C...>(*this,fn);}
    template<class... C,class Fn>
    void each(Fn&& fn) const {visit<false,C...>(*this,fn);}
    template<class... C,class Fn>
    void each_indexed(Fn&& fn){visit<true,C...>(*this,fn);}
    template<class... C,class Fn>
    void each_indexed(Fn&& fn) const {visit<true,C...>(*this,fn);}
    // 固定步按指定顺序访问有效槽位，回调与 each_indexed 一致。
    template<class... C,class Fn>
    void visit_at(std::size_t index,Fn&& fn){
        if(index>=size())throw std::out_of_range("actor slot");
        visit_row<true,C...>(index,(*this)[index],fn);
    }

private:
    // 只读世界也要限制裸指针和独占指针指向的组件。切换控制权仅改变 AI 可见性。
    template<class C,class Row>
    static std::conditional_t<std::is_const_v<Row>,const C,C>* select(Row& actor) noexcept {
        if constexpr(std::same_as<C,AIState>)return actor.ai_controlled()?&actor.ai:nullptr;
        else if constexpr(std::same_as<C,MotionState>)return &actor;
        else if constexpr(std::same_as<C,CharacterState>)return actor.character;
        else if constexpr(std::same_as<C,ActorInputState>)return actor.control.get();
        else if constexpr(std::same_as<C,AbilityRuntime>)return actor.combat.get();
        else if constexpr(std::same_as<C,BehaviorState>)return &actor.behavior;
        else if constexpr(std::same_as<C,SpawnState>)return &actor.spawn;
        else if constexpr(std::same_as<C,ScheduleState>)return &actor.schedule;
        else if constexpr(std::same_as<C,ReactionState>)return &actor.reaction;
        else if constexpr(std::same_as<C,ActionState>)return &actor.action;
        else static_assert(!std::same_as<C,C>,"Unknown actor component");
    }

    template<bool Indexed,class... C,class Row,class Fn>
    static void visit_row(std::size_t index,Row& actor,Fn& fn){
        auto invoke=[&](auto*... components){
            if((...&&components)){
                if constexpr(Indexed)fn(index,actor,*components...);
                else fn(actor,*components...);
            }
        };
        invoke(select<C>(actor)...);
    }
    template<bool Indexed,class... C,class World,class Fn>
    static void visit(World& world,Fn& fn){
        for(std::size_t i=0;i<world.size();++i)visit_row<Indexed,C...>(i,world[i],fn);
    }
};
}
