#pragma once
#include "nautilus/universe_types.hpp"
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
namespace nautilus {
// 一个世界一个注册表。只同步编号与归属，不在锁内执行业务、访问场景或等待任务。
class EntityRegistry {
public:
    static constexpr EntityId limit=max_entity_id;
    explicit EntityRegistry(EntityId next=1):next_(next),restore_limit_(next){
        if(!next||next>limit+1)throw std::invalid_argument("实体编号水位无效");
    }
    // 读档阶段结束后，外部快照不能重新注册本世界已销毁的旧编号。
    void finish_restore(){std::lock_guard lock(mutex_);restore_limit_=1;}
    EntityId next()const{std::lock_guard lock(mutex_);return next_;}
    std::optional<EntityRecord> lookup(EntityId id)const{
        std::lock_guard lock(mutex_);
        auto it=entries_.find(id);
        if(it==entries_.end())return {};
        return it->second;
    }
    EntityId create(EntityKind kind,uint64_t owner){
        std::lock_guard lock(mutex_);
        if(kind>EntityKind::drop||(!owner&&kind!=EntityKind::character))throw std::invalid_argument("无效的实体类型或归属");
        if(next_>limit)throw std::overflow_error("实体编号耗尽");
        entries_.emplace(next_,EntityRecord{kind,owner});
        return next_++;
    }
    bool restore(EntityId id,EntityKind kind,uint64_t owner){
        std::lock_guard lock(mutex_);
        return kind<=EntityKind::drop&&id&&id<restore_limit_&&(owner||kind==EntityKind::character)&&
            entries_.emplace(id,EntityRecord{kind,owner}).second;
    }
    bool transfer(EntityId id,EntityRecord from,uint64_t to){
        std::lock_guard lock(mutex_);
        auto it=entries_.find(id);
        if(it==entries_.end()||it->second!=from||from.instance_id==to||
           (from.kind!=EntityKind::character&&(from.kind!=EntityKind::drop||!to)))return false;
        it->second.instance_id=to;
        return true;
    }
    bool retire(EntityId id,EntityRecord expected){
        std::lock_guard lock(mutex_);
        auto it=entries_.find(id);
        if(it==entries_.end()||it->second!=expected)return false;
        entries_.erase(it);return true;
    }
    void destroy_instance(uint64_t owner){
        std::lock_guard lock(mutex_);
        std::erase_if(entries_,[&](const auto& row){return owner&&row.second.instance_id==owner;});
    }
    bool restore_surface(uint64_t owner,const PlanetProgress& state){
        for(auto id:state.resource_ids)if(!restore(id,EntityKind::resource,owner))return false;
        for(auto b:state.bushes)if(!restore(b.id,EntityKind::bush,owner))return false;
        for(auto b:state.buildings)if(!restore(b.id,EntityKind::building,owner))return false;
        for(auto actor:state.spawns){
            if(actor.kind!=EntityKind::npc&&actor.kind!=EntityKind::monster&&actor.kind!=EntityKind::animal)return false;
            if(!restore(actor.id,actor.kind,owner))return false;
        }
        for(const auto& job:state.production_history)if(job.building_id>=restore_limit_)return false;
        return true;
    }
private:
    mutable std::mutex mutex_;
    std::map<EntityId,EntityRecord> entries_;
    EntityId next_;
    EntityId restore_limit_;
};
inline EntityKind generated_kind(uint32_t kind){
    if(kind==NAUTILUS_RABBIT)return EntityKind::animal;
    if(kind==NAUTILUS_BEAST)return EntityKind::monster;
    return EntityKind::npc;
}
using WorldEntities=std::shared_ptr<EntityRegistry>;
// 场景持有固定实例的写入能力。候选场景未发布就退出时，撤销本次新建的实体。
class SceneEntities {
    struct State {
        WorldEntities registry;
        uint64_t owner;
        bool staging=true,restoring=false;
        std::vector<SpawnIdentity> created,spawns;
        size_t cursor=0;
        std::array<EntityId,NAUTILUS_GENERATED_RESOURCES> resources{};
        EntityId first_bush=0;
        State(WorldEntities source,uint64_t id,const PlanetProgress* saved)
            :registry(std::move(source)),owner(id),restoring(saved!=nullptr){
            if(saved){
                spawns=saved->spawns;
                resources=saved->resource_ids;
                first_bush=saved->bushes.at(0).id;
            }
        }
        ~State(){
            for(auto [id,kind]:created)registry->retire(id,{kind,owner});
        }
    };
    std::shared_ptr<State> state_;
public:
    SceneEntities():SceneEntities(std::make_shared<EntityRegistry>(),1,nullptr){publish();}
    SceneEntities(WorldEntities registry,uint64_t owner,const PlanetProgress* saved)
        :state_(std::make_shared<State>(std::move(registry),owner,saved)){}
    bool restoring()const{return state_->restoring;}
    EntityId spawn(EntityKind kind)const{
        auto& s=*state_;
        if(kind==EntityKind::character||kind==EntityKind::drop)throw std::invalid_argument("跨实例实体由宿主创建");
        if(s.staging)s.created.push_back({0,kind});
        auto id=s.registry->create(kind,s.owner);
        if(s.staging)s.created.back().id=id;
        return id;
    }
    // 初始化生成区时即按原始地物编号入格。玩家种植的果丛在生成角色之后恢复。
    EntityId initial_bush()const{return restoring()?state_->first_bush:spawn(EntityKind::bush);}
    EntityId resource(size_t i)const{return restoring()?state_->resources.at(i):spawn(EntityKind::resource);}
    EntityId actor(EntityKind kind)const{
        auto& s=*state_;
        if(!restoring())return spawn(kind);
        if(s.cursor>=s.spawns.size()||s.spawns[s.cursor].kind!=kind)throw std::runtime_error("生成角色身份不匹配");
        return s.spawns[s.cursor++].id;
    }
    void validate()const{
        if(state_->cursor!=state_->spawns.size())throw std::runtime_error("生成角色数量不匹配");
    }
    void publish()const{
        auto& s=*state_;
        s.staging=s.restoring=false;
        s.created.clear();s.spawns.clear();s.cursor=0;
    }
    void retire(EntityId id,EntityKind kind)const{
        if(!state_->registry->retire(id,{kind,state_->owner}))throw std::logic_error("实体归属错误");
    }
    // 预留编号，扣款或构造失败时自动撤销，编号不复用。
    class Reservation {
        const SceneEntities& scene_;
        EntityKind kind_;
        EntityId id_;
    public:
        Reservation(const SceneEntities& scene,EntityKind kind):scene_(scene),kind_(kind),id_(scene.spawn(kind)){}
        Reservation(const Reservation&)=delete;
        ~Reservation(){if(id_)scene_.retire(id_,kind_);}
        EntityId id()const{return id_;}
        void commit(){id_=0;}
    };
};
}
