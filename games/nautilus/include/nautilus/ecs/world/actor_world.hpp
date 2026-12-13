#pragma once
#include "gamekit/actor/registry.hpp"
#include "nautilus/ecs/components/actor_runtime.hpp"
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace nautilus {
// 仅声明本次装配必须具备的可选组件。行内常驻组件无需检查。
struct ActorRequirements {
    bool input=false;
    bool ability=false;
    bool character=false;
};

// 每个场景只有一份连续角色行和编号索引。跨帧只保存 ActorId，使用时重新查询。
class ActorWorld final : private gamekit::actor::Registry<ActorRuntime> {
    using Registry=gamekit::actor::Registry<ActorRuntime>;
public:
    using Registry::Snapshot;
    using Registry::size;
    using Registry::operator[];
    using Registry::begin;
    using Registry::end;
    using Registry::index_of;
    using Registry::find;
    using Registry::find_by_session;

    // 单写者场景内的借用计数。只读查询也要阻止通过其他引用改动成员。
    class StructureLock {
        friend class ActorWorld;
        std::size_t* depth_;
        explicit StructureLock(std::size_t& depth) noexcept:depth_(&depth){++depth;}
    public:
        StructureLock(StructureLock&& other) noexcept:depth_(std::exchange(other.depth_,nullptr)){}
        ~StructureLock(){if(depth_)--*depth_;}
    };
    [[nodiscard]] StructureLock lock_structure() const noexcept {return StructureLock(structure_.borrows);}
    bool structure_locked() const noexcept {return structure_.borrows!=0;}
    std::uint64_t revision() const noexcept {return structure_.revision;}

    ActorWorld()=default;
    ActorWorld(ActorWorld&& other){*this=std::move(other);}
    ActorWorld& operator=(ActorWorld&& other){
        if(this==&other)return *this;
        if(structure_locked()||other.structure_locked())throw std::logic_error("actor world is locked");
        // 版本属于世界本身，整表发布后两边的旧计划都要失效。
        Registry::operator=(std::exchange(static_cast<Registry&>(other),Registry{}));
        rebind();
        ++other.structure_.revision;
        return *this;
    }

    static bool satisfies(const ActorRuntime& actor,ActorRequirements required) noexcept {
        return (!required.input||actor.control)&&(!required.ability||actor.combat)&&
               (!required.character||actor.character);
    }
    [[nodiscard]] bool append(ActorRuntime&& actor,ActorRequirements required={}){
        return insert(size(),std::move(actor),required);
    }
    [[nodiscard]] bool insert(std::size_t index,ActorRuntime&& actor,ActorRequirements required={}){
        if(structure_locked()||!satisfies(actor,required)||!Registry::insert(index,std::move(actor)))return false;
        (*this)[index].structure_=&structure_;
        ++structure_.revision;
        return true;
    }
    [[nodiscard]] bool replace(std::size_t index,ActorRuntime&& actor,ActorRequirements required={}){
        if(structure_locked()||!satisfies(actor,required)||!Registry::replace(index,std::move(actor)))return false;
        (*this)[index].structure_=&structure_;
        ++structure_.revision;
        return true;
    }
    [[nodiscard]] bool erase(ActorId id) noexcept {
        return !structure_locked()&&record(Registry::erase(id));
    }
    [[nodiscard]] bool restore(Snapshot&& rows){
        if(structure_locked()||!Registry::restore(std::move(rows)))return false;
        rebind();
        return true;
    }
    [[nodiscard]] bool acquire(ActorId id,std::uint64_t player,std::uint64_t session) noexcept {
        return !structure_locked()&&record(Registry::acquire(id,player,session));
    }
    [[nodiscard]] bool release(ActorId id,std::uint64_t session,ControllerKind next) noexcept {
        return !structure_locked()&&record(Registry::release(id,session,next));
    }
    [[nodiscard]] bool assign(ActorId id,ControllerKind kind) noexcept {
        if(structure_locked())return false;
        const auto* actor=find(id);
        if(!actor||actor->player_controlled())return false;
        return actor->controller().kind==kind||record(Registry::assign(id,kind));
    }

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

    // 按槽位遍历组件交集。回调可写组件字段，增删组件和替换行须推迟到遍历结束。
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
        visit_slot<C...>(*this,index,fn);
    }
    template<class... C,class Fn>
    void visit_at(std::size_t index,Fn&& fn) const {
        visit_slot<C...>(*this,index,fn);
    }

private:
    friend class ActorChanges;
    mutable ActorStructure structure_;
    void rebind() noexcept{
        for(auto& actor:*this)actor.structure_=&structure_;
        ++structure_.revision;
    }

    bool record(bool success) noexcept {
        if(success)++structure_.revision;
        return success;
    }

    // 只读世界也要限制裸指针和独占指针指向的组件。切换控制权仅改变 AI 可见性。
    template<class C,class Row>
    static std::conditional_t<std::is_const_v<Row>,const C,C>* select(Row& actor) noexcept {
        if constexpr(std::same_as<C,AIState>)return actor.ai_controlled()?&actor.ai:nullptr;
        else if constexpr(std::same_as<C,ActorProfile>)return &actor.profile;
        else if constexpr(std::same_as<C,MotionState>)return &actor;
        else if constexpr(std::same_as<C,CharacterState>)return actor.character.get();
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
        const auto lock=world.lock_structure();
        for(std::size_t i=0;i<world.size();++i)visit_row<Indexed,C...>(i,world[i],fn);
    }
    template<class... C,class World,class Fn>
    static void visit_slot(World& world,std::size_t index,Fn& fn){
        if(index>=world.size())throw std::out_of_range("actor slot");
        const auto lock=world.lock_structure();
        visit_row<true,C...>(index,world[index],fn);
    }
};
}
