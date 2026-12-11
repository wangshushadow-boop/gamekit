#include "nautilus/actor/actor_registry.hpp"
#include <stdexcept>
#include <utility>
namespace nautilus {
ActorRegistry::ActorRegistry(size_t count):rows_(count){
    if(count==0)return; // 权威场景允许空角色目录
    rows_.front().player_id=rows_.front().session=1;
    rows_.front().control=std::make_unique<PlayerState>();
    rows_.front().combat=std::make_unique<AbilityRuntime>();
}
void ActorRegistry::assign_id(size_t index,ActorId id){
    auto& actor=rows_.at(index);
    if(!id)throw std::invalid_argument("zero actor id");
    if(actor.id==id)return;
    if(!indices_.emplace(id,index).second)throw std::logic_error("duplicate actor id");
    if(actor.id)indices_.erase(actor.id);
    actor.authority_hits.reset(); // 新实例不继承旧权威命中与采样账本
    if(actor.control)actor.control->results_.clear();
    actor.id=id;
}
void ActorRegistry::append(ActorRuntime actor){insert(std::move(actor),rows_.size());}
void ActorRegistry::insert(ActorRuntime actor,size_t index){
    if(index>rows_.size()||!actor.id||indices_.contains(actor.id))throw std::logic_error("invalid actor insertion");
    const auto id=actor.id;
    // 先准备 ID 索引，插入失败时不发布角色。
    indices_.emplace(id,index);
    try{rows_.insert(rows_.begin()+static_cast<std::ptrdiff_t>(index),std::move(actor));}
    catch(...){indices_.erase(id);throw;}
    for(size_t i=index;i<rows_.size();++i)indices_.at(rows_[i].id)=i;
}
void ActorRegistry::erase(ActorId id){
    const auto it=indices_.find(id);
    if(it==indices_.end())throw std::logic_error("unknown actor");
    const auto index=it->second;
    indices_.erase(it);
    rows_.erase(rows_.begin()+static_cast<std::ptrdiff_t>(index));
    for(size_t i=index;i<rows_.size();++i)indices_.at(rows_[i].id)=i;
}
std::optional<size_t> ActorRegistry::index_of(ActorId id) const noexcept{
    const auto it=indices_.find(id);
    return it==indices_.end()?std::nullopt:std::optional<size_t>(it->second);
}
}
