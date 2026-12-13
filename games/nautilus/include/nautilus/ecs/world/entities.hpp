#pragma once
#include "nautilus/universe_types.hpp"
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <span>

namespace nautilus {
// 一个世界一个注册表。只同步编号与归属，不在锁内执行业务、访问场景或等待任务。
class EntityRegistry {
public:
    static constexpr EntityId limit=max_entity_id;
    explicit EntityRegistry(EntityId next=1);
    EntityId next()const;
    std::optional<EntityRecord> lookup(EntityId id)const;
    EntityId create(EntityKind kind,uint64_t owner);
    bool transfer(EntityId id,EntityRecord from,uint64_t to);
    bool transfer_group(std::span<const EntityId> ids,uint64_t from,uint64_t to);
    bool retire(EntityId id,EntityRecord expected);
    void destroy_instance(uint64_t owner);

    // 只接受存档水位以下、从未登记过的编号。地表所有编号一次提交。
    bool restore(EntityId id,EntityKind kind,uint64_t owner);
    bool restore_surface(uint64_t owner,const PlanetProgress& state);
    void finish_restore();
private:
    friend class SceneEntities;
    using Entries=std::map<EntityId,EntityRecord>;
    EntityId allocate(Entries& target,EntityKind kind,uint64_t owner);
    void publish(const Entries& saved,Entries& created);
    void remove(Entries::iterator it);

    mutable std::mutex mutex_;
    Entries entries_,retired_during_restore_;
    EntityId next_,restore_limit_;
};
using WorldEntities=std::shared_ptr<EntityRegistry>;

// 同一实例的副本共享候选状态，由场景的唯一写入者操作。发布前只消耗编号。
class SceneEntities {
public:
    SceneEntities();
    SceneEntities(WorldEntities registry,uint64_t owner,const PlanetProgress* saved);
    bool restoring()const;
    EntityId spawn(EntityKind kind)const;
    void retire(EntityId id,EntityKind kind)const;

    EntityId initial_bush()const;
    EntityId resource(size_t i)const;
    const SpawnIdentity* restored_actor(EntityKind kind,const std::string& definition_id)const;
    void validate()const;
    void publish()const;

    class Reservation;
private:
    struct State;
    std::shared_ptr<State> state_;
    bool discard(EntityId id,EntityKind kind)const;
};

// 预留编号，扣款或构造失败时自动撤销，编号不复用。
class SceneEntities::Reservation {
    SceneEntities scene_;
    EntityKind kind_;
    EntityId id_;
public:
    Reservation(const SceneEntities& scene,EntityKind kind):scene_(scene),kind_(kind),id_(scene.spawn(kind)){}
    Reservation(const Reservation&)=delete;
    ~Reservation(){if(id_)scene_.discard(id_,kind_);}
    EntityId id()const{return id_;}
    void commit(){id_=0;}
};
}
