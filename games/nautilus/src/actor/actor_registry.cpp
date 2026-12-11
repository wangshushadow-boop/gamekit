#include "nautilus/actor/actor_registry.hpp"
#include <stdexcept>
#include <utility>
namespace nautilus {
ActorRegistry::ActorRegistry(size_t count):rows_(count){
    if(count==0)throw std::invalid_argument("actor registry requires player");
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
void ActorRegistry::append(ActorRuntime actor){
    if(!actor.id||indices_.contains(actor.id))throw std::logic_error("invalid actor id");
    const auto id=actor.id;
    rows_.push_back(std::move(actor));
    try{indices_.emplace(id,rows_.size()-1);}catch(...){rows_.pop_back();throw;}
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
