#include "nautilus/ecs/world/entities.hpp"
#include <set>
#include <utility>

namespace nautilus {
namespace {
bool valid_record(EntityKind kind,uint64_t owner){
    return kind<=EntityKind::drop&&(owner||kind==EntityKind::character);
}
bool scene_local(EntityKind kind){
    return kind>EntityKind::character&&kind<EntityKind::drop;
}

// 地表读档和休眠唤醒使用同一组身份。已拆除建筑的生产历史不创建实体。
bool collect_surface(std::map<EntityId,EntityRecord>& records,uint64_t owner,const PlanetProgress& state){
    if(!owner||state.bushes.empty())return false;
    auto add=[&](EntityId id,EntityKind kind){
        return id&&records.emplace(id,EntityRecord{kind,owner}).second;
    };
    for(auto id:state.resource_ids)if(!add(id,EntityKind::resource))return false;
    for(const auto& bush:state.bushes)if(!add(bush.id,EntityKind::bush))return false;
    for(const auto& building:state.buildings)if(!add(building.id,EntityKind::building))return false;
    for(const auto& actor:state.spawns){
        if(actor.kind<EntityKind::npc||actor.kind>EntityKind::boss||!add(actor.id,actor.kind))return false;
    }
    return true;
}
}

EntityRegistry::EntityRegistry(EntityId next):next_(next),restore_limit_(next){
    if(!next||next>limit+1)throw std::invalid_argument("实体编号水位无效");
}
EntityId EntityRegistry::next()const{
    std::lock_guard lock(mutex_);
    return next_;
}
std::optional<EntityRecord> EntityRegistry::lookup(EntityId id)const{
    std::lock_guard lock(mutex_);
    auto it=entries_.find(id);
    if(it==entries_.end())return {};
    return it->second;
}
EntityId EntityRegistry::allocate(Entries& target,EntityKind kind,uint64_t owner){
    if(!valid_record(kind,owner))throw std::invalid_argument("无效的实体类型或归属");
    std::lock_guard lock(mutex_);
    if(next_>limit)throw std::overflow_error("实体编号耗尽");
    target.emplace(next_,EntityRecord{kind,owner});
    return next_++;
}
EntityId EntityRegistry::create(EntityKind kind,uint64_t owner){
    return allocate(entries_,kind,owner);
}
void EntityRegistry::publish(const Entries& saved,Entries& created){
    // 预检场景使用独立临时表，只有正式发布时才复核休眠实体是否仍归本实例。
    std::lock_guard lock(mutex_);
    for(const auto& [id,record]:saved){
        auto it=entries_.find(id);
        if(it==entries_.end()||it->second!=record)throw std::runtime_error("地表实体归属错误");
    }
    entries_.merge(created);
}
bool EntityRegistry::transfer(EntityId id,EntityRecord from,uint64_t to){
    if(from.instance_id==to||(from.kind!=EntityKind::character&&(from.kind!=EntityKind::drop||!to)))return false;
    std::lock_guard lock(mutex_);
    auto it=entries_.find(id);
    if(it==entries_.end()||it->second!=from)return false;
    it->second.instance_id=to;
    return true;
}
bool EntityRegistry::transfer_group(std::span<const EntityId> ids,uint64_t from,uint64_t to){
    if(ids.empty()||!from||!to||from==to)return false;
    if(ids.size()==1)return transfer(ids.front(),{EntityKind::character,from},to);
    const std::set<EntityId> members(ids.begin(),ids.end());
    if(members.size()!=ids.size())return false;
    // 在同一把登记锁内复核并发布。其他实例无法观察到部分成员已迁移的状态。
    std::lock_guard lock(mutex_);
    for(auto id:members){
        const auto entry=entries_.find(id);
        if(entry==entries_.end()||entry->second!=EntityRecord{EntityKind::character,from})return false;
    }
    for(auto id:members)entries_.at(id).instance_id=to;
    return true;
}
void EntityRegistry::remove(Entries::iterator it){
    // 读档尚未结束时，保留已经注销的旧号，防止后续记录将其重新登记。
    if(it->first<restore_limit_)retired_during_restore_.insert(entries_.extract(it));
    else entries_.erase(it);
}
bool EntityRegistry::retire(EntityId id,EntityRecord expected){
    std::lock_guard lock(mutex_);
    auto it=entries_.find(id);
    if(it==entries_.end()||it->second!=expected)return false;
    remove(it);
    return true;
}
void EntityRegistry::destroy_instance(uint64_t owner){
    if(!owner)return;
    std::lock_guard lock(mutex_);
    for(auto it=entries_.begin();it!=entries_.end();){
        if(it->second.instance_id==owner)remove(it++);
        else ++it;
    }
}
bool EntityRegistry::restore(EntityId id,EntityKind kind,uint64_t owner){
    std::lock_guard lock(mutex_);
    return valid_record(kind,owner)&&id&&id<restore_limit_&&!retired_during_restore_.contains(id)&&
        entries_.emplace(id,EntityRecord{kind,owner}).second;
}
bool EntityRegistry::restore_surface(uint64_t owner,const PlanetProgress& state){
    Entries records;
    if(!collect_surface(records,owner,state))return false;
    // 候选节点已在锁外构造。复核水位和全局冲突后直接转移节点，失败不改动原表。
    std::lock_guard lock(mutex_);
    for(const auto& job:state.production_history)if(!job.building_id||job.building_id>=restore_limit_)return false;
    for(const auto& [id,record]:records){
        if(id>=restore_limit_||entries_.contains(id)||retired_during_restore_.contains(id))return false;
    }
    entries_.merge(records);
    return true;
}
void EntityRegistry::finish_restore(){
    std::lock_guard lock(mutex_);
    restore_limit_=1;
    retired_during_restore_.clear();
}

struct SceneEntities::State {
    WorldEntities registry;
    uint64_t owner;
    bool staging=true;
    EntityRegistry::Entries created,saved;
    std::vector<SpawnIdentity> spawns;
    size_t cursor=0;
    std::array<EntityId,NAUTILUS_GENERATED_RESOURCES> resources{};
    EntityId first_bush=0;
};

SceneEntities::SceneEntities():SceneEntities(std::make_shared<EntityRegistry>(),1,nullptr){publish();}
SceneEntities::SceneEntities(WorldEntities registry,uint64_t owner,const PlanetProgress* saved)
    :state_(std::make_shared<State>()){
    if(!registry||!owner)throw std::invalid_argument("场景实体归属无效");
    auto& s=*state_;
    s.registry=std::move(registry);
    s.owner=owner;
    if(saved){
        if(!collect_surface(s.saved,owner,*saved))throw std::runtime_error("地表实体编号无效");
        s.spawns=saved->spawns;
        s.resources=saved->resource_ids;
        s.first_bush=saved->bushes.front().id;
    }
}
bool SceneEntities::restoring()const{return !state_->saved.empty();}
EntityId SceneEntities::spawn(EntityKind kind)const{
    if(!scene_local(kind))throw std::invalid_argument("场景不能创建此类实体");
    auto& s=*state_;
    return s.staging?s.registry->allocate(s.created,kind,s.owner):s.registry->create(kind,s.owner);
}
bool SceneEntities::discard(EntityId id,EntityKind kind)const{
    if(!scene_local(kind))return false;
    auto& s=*state_;
    if(!s.staging)return s.registry->retire(id,{kind,s.owner});
    // 候选只能撤销本次创建的编号，不能修改原场景的登记。
    auto it=s.created.find(id);
    if(it==s.created.end()||it->second.kind!=kind)return false;
    s.created.erase(it);
    return true;
}
void SceneEntities::retire(EntityId id,EntityKind kind)const{
    if(!discard(id,kind))throw std::logic_error("实体归属错误");
}
EntityId SceneEntities::initial_bush()const{return restoring()?state_->first_bush:spawn(EntityKind::bush);}
EntityId SceneEntities::resource(size_t i)const{return restoring()?state_->resources.at(i):spawn(EntityKind::resource);}
const SpawnIdentity* SceneEntities::restored_actor(EntityKind kind,const std::string& definition_id)const{
    if(!restoring())return nullptr;
    auto& s=*state_;
    if(s.cursor>=s.spawns.size()||s.spawns[s.cursor].kind!=kind||s.spawns[s.cursor].definition_id!=definition_id)
        throw std::runtime_error("生成角色身份不匹配");
    return &s.spawns[s.cursor++];
}
void SceneEntities::validate()const{
    if(state_->cursor!=state_->spawns.size())throw std::runtime_error("生成角色数量不匹配");
}
void SceneEntities::publish()const{
    validate();
    auto& s=*state_;
    s.registry->publish(s.saved,s.created);
    s.staging=false;
    s.saved.clear();
    s.spawns.clear();
    s.cursor=0;
}
}
