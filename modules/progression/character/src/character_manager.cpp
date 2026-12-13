#include "gamekit/character/character_manager.hpp"
#include "rules.hpp"
#include <map>
#include <set>
#include <utility>

namespace gamekit::character {
using E=CharacterError;

CharacterError CharacterManager::recalculate(CharacterState& state,const CharacterDefinition& d){
    if(!detail::grow(d,state.level,state.base_attributes)||
       !detail::apply_modifiers(state.modifiers,state.base_attributes,state.effective_attributes)||
       !detail::update_capacities(d.resources,state.base_attributes,state.effective_attributes,state.resources))
        return E::invalid_argument;
    return E::none;
}

CharacterError CharacterManager::commit(CharacterState& state,CharacterState next){
    const auto error=recalculate(next,*next.definition);
    if(error==E::none)state=std::move(next);
    return error;
}

CharacterError CharacterManager::register_template(CharacterDefinition definition){
    if(!valid_definition(definition))return E::invalid_argument;
    auto id=definition.id;
    return definitions_.try_emplace(std::move(id),std::move(definition)).second?E::none:E::duplicate_template;
}

Result<CharacterDefinition> CharacterManager::config(std::string_view id) const {
    const auto it=definitions_.find(std::string(id));
    if(it==definitions_.end())return {E::unknown_template};
    return {E::none,it->second};
}

CharacterError CharacterManager::prepare_config(const CharacterDefinition& definition,
                                                std::vector<CharacterState>* pending) const {
    const auto it=definitions_.find(definition.id);
    if(it==definitions_.end())return E::unknown_template;
    if(!valid_definition(definition)||it->second.resources!=definition.resources)return E::invalid_argument;
    for(const auto& state:states_){
        if(state.definition!=&it->second)continue;
        auto next=state;
        if(recalculate(next,definition)!=E::none)return E::invalid_argument;
        if(pending)pending->push_back(std::move(next));
    }
    return E::none;
}

CharacterError CharacterManager::validate_config(const CharacterDefinition& definition) const {
    return prepare_config(definition,nullptr);
}

CharacterError CharacterManager::apply_config(CharacterDefinition definition){
    std::vector<CharacterState> pending;
    const auto error=prepare_config(definition,&pending);
    if(error!=E::none)return error;
    // 原位更新模板，所有角色仍指向同一地址。
    definitions_.at(definition.id)=std::move(definition);
    for(auto& next:pending)*find(next.id)=std::move(next);
    return E::none;
}

CharacterManager::CharacterState* CharacterManager::find(CharacterId id){
    const auto it=indices_.find(id);
    return it==indices_.end()?nullptr:&states_[it->second];
}
const CharacterManager::CharacterState* CharacterManager::find(CharacterId id) const {
    const auto it=indices_.find(id);
    return it==indices_.end()?nullptr:&states_[it->second];
}

CharacterError CharacterManager::insert(CharacterState state){
    if(!state.id)return E::invalid_id;
    const auto [it,inserted]=indices_.emplace(state.id,states_.size());
    if(!inserted)return E::duplicate_id;
    try{states_.push_back(std::move(state));}
    catch(...){indices_.erase(it);throw;}
    return E::none;
}

CharacterError CharacterManager::create(CharacterId id,std::string_view definition_id,std::string_view faction){
    return create_batch({&id,1},definition_id,faction);
}

CharacterError CharacterManager::create_batch(std::span<const CharacterId> ids,std::string_view definition_id,
                                                std::string_view faction){
    const auto it=definitions_.find(std::string(definition_id));
    if(it==definitions_.end())return E::unknown_template;
    if(!faction.empty()&&!detail::valid_identifier(faction))return E::invalid_argument;
    if(ids.empty())return E::none;
    const auto& d=it->second;
    CharacterState initial{0,&d,faction.empty()?d.faction:std::string(faction),d.attributes,d.attributes,{},1,{}};
    for(const auto& [name,rule]:d.resources)initial.resources.set(name,d.attributes.at(rule.capacity));

    // 本批只在末尾追加，失败时撤销新增行，不触碰原有角色和绑定。
    const auto start=states_.size();
    const auto rollback=[&]{
        while(states_.size()>start){
            indices_.erase(states_.back().id);
            states_.pop_back();
        }
    };
    try{
        for(auto id:ids){
            initial.id=id;
            const auto error=insert(initial);
            if(error!=E::none){rollback();return error;}
        }
    }catch(...){rollback();throw;}
    return E::none;
}

CharacterError CharacterManager::destroy(CharacterId id){
    const auto it=indices_.find(id);
    if(it==indices_.end())return E::invalid_id;
    const auto index=it->second;
    if(states_[index].claimed)return E::invalid_state;
    if(index!=states_.size()-1){
        states_[index]=std::move(states_.back());
        indices_.at(states_[index].id)=index;
    }
    states_.pop_back();
    indices_.erase(it);
    return E::none;
}

CharacterError CharacterManager::claim(CharacterId id){
    auto* state=find(id);
    if(!state)return E::invalid_id;
    if(state->claimed)return E::invalid_state;
    state->claimed=true;
    return E::none;
}
void CharacterManager::release_claim(CharacterId id) noexcept {
    if(auto* state=find(id))state->claimed=false;
}

Result<CharacterSnapshot> CharacterManager::get_snapshot(CharacterId id) const {
    const auto* state=find(id);
    if(!state)return {E::invalid_id};
    const auto& d=*state->definition;
    return {E::none,{id,d.id,d.name,state->faction,state->base_attributes,state->effective_attributes,
                     state->resources,state->level,detail::alive(d.resources,state->resources)}};
}

std::vector<Result<CharacterSnapshot>> CharacterManager::get_snapshots(std::span<const CharacterId> ids) const {
    std::vector<Result<CharacterSnapshot>> snapshots;
    snapshots.reserve(ids.size());
    for(auto id:ids)snapshots.push_back(get_snapshot(id));
    return snapshots;
}

CharacterError CharacterManager::set_level(CharacterId id,std::uint32_t level){
    auto* state=find(id);
    if(!state)return E::invalid_id;
    auto next=*state;
    next.level=level;
    return commit(*state,std::move(next));
}

CharacterError CharacterManager::set_modifier(CharacterId id,Modifier modifier){
    auto* state=find(id);
    if(!state)return E::invalid_id;
    auto next=*state;
    detail::upsert(next.modifiers,std::move(modifier));
    return commit(*state,std::move(next));
}

CharacterError CharacterManager::replace_modifiers(CharacterId id,std::string_view source,
                                                   std::span<const Modifier> values){
    auto* state=find(id);
    if(!state)return E::invalid_id;
    auto next=*state;
    if(!detail::replace_source(next.modifiers,source,values))return E::invalid_argument;
    return commit(*state,std::move(next));
}

CharacterError CharacterManager::replace_modifiers_batch(std::span<const ModifierUpdate> updates,bool validate_only){
    // 同一角色的多个来源合并后只重算一次，避免中间容量下降造成资源损失。
    std::map<CharacterId,CharacterState> pending;
    std::set<std::pair<CharacterId,std::string_view>> seen;
    for(const auto& update:updates){
        const auto* state=find(update.id);
        if(!state)return E::invalid_id;
        if(!seen.emplace(update.id,update.source_id).second)return E::invalid_argument;
        auto& next=pending.try_emplace(update.id,*state).first->second;
        if(!detail::replace_source(next.modifiers,update.source_id,update.modifiers))return E::invalid_argument;
    }
    for(auto& [id,next]:pending)
        if(recalculate(next,*next.definition)!=E::none)return E::invalid_argument;
    if(!validate_only)for(auto& [id,next]:pending)*find(id)=std::move(next);
    return E::none;
}

CharacterError CharacterManager::remove_modifiers(CharacterId id,std::string_view source){
    return replace_modifiers(id,source,{});
}

Result<ResourceChange> CharacterManager::apply_resource_delta(CharacterId id,std::string_view key,float delta){
    auto* state=find(id);
    if(!state)return {E::invalid_id};
    return detail::change_resource(state->definition->resources,state->effective_attributes,state->resources,key,delta);
}

Result<CharacterManager::Snapshot> CharacterManager::capture(CharacterId id) const {
    const auto* state=find(id);
    if(!state)return {E::invalid_id};
    return {E::none,{id,state->definition->id,state->faction,state->level,state->resources,state->modifiers}};
}

bool CharacterManager::restore(const Snapshot& saved,CharacterError* error){
    const auto finish=[error](CharacterError code){
        if(error)*error=code;
        return code==E::none;
    };
    const auto it=definitions_.find(saved.definition_id);
    if(it==definitions_.end())return finish(E::unknown_template);
    const auto& d=it->second;
    if(!detail::valid_identifier(saved.faction))return finish(E::invalid_argument);
    CharacterState next{saved.id,&d,saved.faction,{},{},{},saved.level,saved.modifiers};
    // 先重建容量，再校验原始资源，禁止通过夹紧掩盖非法快照。
    if(recalculate(next,d)!=E::none||!detail::valid_resources(d.resources,next.effective_attributes,saved.resources))
        return finish(E::invalid_argument);
    next.resources=saved.resources;
    return finish(insert(std::move(next)));
}
}
