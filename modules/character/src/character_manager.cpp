#include "gamekit/character/character_manager.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

namespace gamekit::character {
namespace {
using E = CharacterError;
bool valid_identifier(std::string_view id) {
    return !id.empty() && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
    });
}
bool valid_transform(Transform t) {
    return std::isfinite(t.x) && std::isfinite(t.y) && std::isfinite(t.z) &&
           std::isfinite(t.yaw_rad);
}
bool valid_modifier(const Modifier& m) {
    return valid_identifier(m.source_id)&&valid_identifier(m.attribute)&&std::isfinite(m.value)&&
        (m.operation==ModifierOperation::add||(m.operation==ModifierOperation::multiply&&m.value>=0));
}
auto key(const Modifier& m) { return std::tie(m.source_id, m.attribute, m.operation); }

bool representable(double value){
    return std::isfinite(value)&&std::abs(value)<=std::numeric_limits<float>::max();
}
}

bool valid_definition(const CharacterDefinition& d) {
    if(d.schema_version!=1||!valid_identifier(d.id)||d.name.empty()||!valid_identifier(d.faction)||
       d.attributes.entries().empty())return false;
    for(const auto& [key,value]:d.attributes.entries())
        if(!valid_identifier(key)||!std::isfinite(value)||value<0)return false;
    for(const auto& [key,value]:d.growth.entries())
        if(!d.attributes.contains(key)||!std::isfinite(value))return false;
    for(const auto& [key,rule]:d.resources)
        if(!valid_identifier(key)||!d.attributes.contains(rule.capacity)||
           (rule.vital&&d.attributes.at(rule.capacity)<1))return false;
    return true;
}
bool CharacterManager::CharacterState::alive()const{
    for(const auto& [name,rule]:definition->resources)
        if(rule.vital&&resources.at(name)<=0)return false;
    return true;
}

// 仅在模板、等级或修正发生变化时计算，固定按来源顺序先加后乘。
CharacterError CharacterManager::recalculate(CharacterState& state,const CharacterDefinition& d){
    if(!state.level)return E::invalid_argument;
    auto& mods=state.modifiers;
    std::sort(mods.begin(),mods.end(),[](const auto& a,const auto& b){return key(a)<key(b);});
    for(size_t i=0;i<mods.size();++i)
        if(!valid_modifier(mods[i])||!d.attributes.contains(mods[i].attribute)||
           (i&&key(mods[i-1])==key(mods[i])))return E::invalid_argument;
    auto base=d.attributes;
    for(const auto& [name,rate]:d.growth.entries()){
        const double value=base.at(name)+double(rate)*(state.level-1);
        if(!representable(value)||value<0)return E::invalid_argument;
        base.set(name,static_cast<float>(value));
    }
    auto effective=base;
    for(const auto& [name,value]:base.entries()){
        double sum=value,product=1;
        for(const auto& m:mods)if(m.attribute==name){
            if(m.operation==ModifierOperation::add)sum+=m.value;
            else product*=m.value;
        }
        if(!representable(sum*product))return E::invalid_argument;
        if(sum*product!=value)effective.set(name,static_cast<float>(std::max(0.,sum*product)));
    }
    for(const auto& [name,rule]:d.resources){
        if(rule.vital&&base.at(rule.capacity)<1)return E::invalid_argument;
        if(rule.vital&&effective.at(rule.capacity)<1)effective.set(rule.capacity,1);
    }
    for(const auto& [name,rule]:d.resources){
        const float limit=effective.at(rule.capacity);
        if(!state.resources.contains(name)||state.resources.at(name)>limit)state.resources.set(name,limit);
    }
    state.base_attributes=std::move(base);
    state.effective_attributes=std::move(effective);
    return E::none;
}

CharacterError CharacterManager::register_template(CharacterDefinition d) {
    if (!valid_definition(d)) return E::invalid_argument;
    if (definitions_.contains(d.id)) return E::duplicate_template;
    auto id = d.id;
    definitions_.emplace(std::move(id), std::move(d));
    return E::none;
}
CharacterError CharacterManager::replace_template(CharacterDefinition d,bool validate_only){
    auto it=definitions_.find(d.id);
    if(it==definitions_.end()||!valid_definition(d))return E::invalid_argument;
    if(it->second.resources!=d.resources)return E::invalid_argument;
    auto next=states_;
    for(auto& state:next)if(state.definition==&it->second&&recalculate(state,d)!=E::none)
        return E::invalid_argument;
    if(!validate_only){it->second=std::move(d);states_.swap(next);}
    return E::none;
}
CharacterManager::CharacterState* CharacterManager::find(CharacterId id) {
    auto it = indices_.find(id);
    return it == indices_.end() ? nullptr : &states_[it->second];
}
const CharacterManager::CharacterState* CharacterManager::find(CharacterId id) const {
    auto it = indices_.find(id);
    return it == indices_.end() ? nullptr : &states_[it->second];
}
Result<CharacterId> CharacterManager::create(std::string_view definition_id,
                                             std::string_view faction, Transform transform) {
    if (!next_id_) return {E::id_exhausted};
    return create_with_id(next_id_, definition_id, faction, transform);
}
Result<CharacterId> CharacterManager::create_with_id(CharacterId id, std::string_view definition_id,
                                                     std::string_view faction, Transform transform) {
    auto it = definitions_.find(std::string(definition_id));
    if (it == definitions_.end()) return {E::unknown_template};
    const auto& d = it->second;
    if ((!faction.empty() && !valid_identifier(faction)) || !valid_transform(transform))
        return {E::invalid_argument};
    if (!id || indices_.contains(id)) return {E::invalid_argument};
    CharacterState state{id,&d,faction.empty()?d.faction:std::string(faction),transform,d.attributes,d.attributes,{}};
    for(const auto& [key,rule]:d.resources)state.resources.set(key,d.attributes.at(rule.capacity));
    states_.push_back(std::move(state));
    try { indices_.emplace(id, states_.size() - 1); }
    catch (...) { states_.pop_back(); throw; }
    if (next_id_ && id >= next_id_) next_id_ = id + 1; // 无符号溢出至 0 后拒绝继续分配
    return {E::none, id};
}
Result<std::vector<CharacterId>> CharacterManager::create_batch(std::string_view definition_id,
                                                                 std::size_t count) {
    if (!definitions_.contains(std::string(definition_id))) return {E::unknown_template};
    if (count && (next_id_ == 0 || count - 1 > std::numeric_limits<CharacterId>::max() - next_id_))
        return {E::id_exhausted};
    if (count > states_.max_size() - states_.size()) return {E::invalid_argument};
    std::vector<CharacterId> ids;
    ids.reserve(count);
    // 容量预留；发生分配异常时回滚已创建的实例，ID 不复用。
    states_.reserve(states_.size() + count);
    indices_.reserve(indices_.size() + count);
    try {
        for (std::size_t i = 0; i < count; ++i) {
            auto result = create(definition_id);
            if (!result) {
                for (auto id : ids) destroy(id);
                return {result.error};
            }
            ids.push_back(result.value);
        }
    } catch (...) {
        for (auto id : ids) destroy(id);
        throw;
    }
    return {E::none, std::move(ids)};
}
CharacterError CharacterManager::destroy(CharacterId id) {
    auto it = indices_.find(id);
    if (it == indices_.end()) return E::invalid_id;
    const auto index = it->second;
    if (states_[index].claimed) return E::invalid_state;
    if (index != states_.size() - 1) {
        states_[index] = std::move(states_.back());
        indices_.at(states_[index].id) = index;
    }
    states_.pop_back();
    indices_.erase(it);
    return E::none;
}
CharacterError CharacterManager::claim(CharacterId id) {
    auto* s = find(id);
    if (!s) return E::invalid_id;
    if (s->claimed) return E::invalid_state;
    s->claimed = true;
    return E::none;
}
void CharacterManager::release_claim(CharacterId id) noexcept {
    if (auto* s = find(id)) s->claimed = false;
}
Result<CharacterSnapshot> CharacterManager::get_snapshot(CharacterId id) const {
    const auto* s = find(id);
    if (!s) return {E::invalid_id};
    const auto& d = *s->definition;
    return {E::none, {s->id, d.id, d.name, s->faction, s->transform,
                      s->base_attributes,s->effective_attributes,s->resources,s->level,s->alive()}};
}
std::vector<Result<CharacterSnapshot>> CharacterManager::get_snapshots(std::span<const CharacterId> ids) const {
    std::vector<Result<CharacterSnapshot>> snapshots;
    snapshots.reserve(ids.size());
    for (auto id : ids) snapshots.push_back(get_snapshot(id));
    return snapshots;
}
CharacterError CharacterManager::update_modifiers(CharacterState& s, std::vector<Modifier> modifiers) {
    auto next=s;
    next.modifiers=std::move(modifiers);
    if(recalculate(next,*s.definition)!=E::none)return E::invalid_argument;
    s=std::move(next);
    return E::none;
}
CharacterError CharacterManager::set_modifier(CharacterId id, Modifier modifier) {
    auto* s = find(id);
    if (!s) return E::invalid_id;
    if (!valid_modifier(modifier)) return E::invalid_argument;
    auto modifiers = s->modifiers;
    auto it = std::find_if(modifiers.begin(), modifiers.end(), [&](const auto& m) { return key(m) == key(modifier); });
    if (it == modifiers.end()) modifiers.push_back(std::move(modifier));
    else *it = std::move(modifier);
    return update_modifiers(*s, std::move(modifiers));
}
CharacterError CharacterManager::replace_modifiers(CharacterId id, std::string_view source_id,
                                                   std::span<const Modifier> replacement) {
    auto* s = find(id);
    if (!s) return E::invalid_id;
    if (!valid_identifier(source_id)) return E::invalid_argument;
    auto modifiers = s->modifiers;
    std::erase_if(modifiers, [&](const auto& m) { return m.source_id == source_id; });
    for (const auto& m : replacement) {
        if (m.source_id != source_id || !valid_modifier(m) ||
            std::any_of(modifiers.begin(), modifiers.end(), [&](const auto& old) { return key(old) == key(m); }))
            return E::invalid_argument;
        modifiers.push_back(m);
    }
    return update_modifiers(*s, std::move(modifiers));
}
CharacterError CharacterManager::replace_modifiers_batch(std::span<const ModifierUpdate> updates,bool validate_only){
    // 候选状态仍引用本管理器的稳定定义；多角色装备同时更新或全部回滚。
    auto original=states_;
    try{
        for(const auto& update:updates){
            auto result=replace_modifiers(update.id,update.source,update.modifiers);
            if(result!=E::none){states_.swap(original);return result;}
        }
    }catch(...){states_.swap(original);throw;}
    if(validate_only)states_.swap(original);
    return E::none;
}
CharacterError CharacterManager::remove_modifiers(CharacterId id, std::string_view source_id) {
    auto* s = find(id);
    if (!s) return E::invalid_id;
    if (!valid_identifier(source_id)) return E::invalid_argument;
    auto modifiers = s->modifiers;
    std::erase_if(modifiers, [&](const auto& m) { return m.source_id == source_id; });
    return update_modifiers(*s, std::move(modifiers));
}
Result<ResourceChange> CharacterManager::apply_resource_delta(CharacterId id,std::string_view key,float delta){
    auto* s=find(id);
    if(!s)return {E::invalid_id};
    const auto it=s->definition->resources.find(key);
    if(it==s->definition->resources.end()||!std::isfinite(delta))return {E::invalid_argument};
    if(!s->alive())return {E::invalid_state};
    const auto limit=s->effective_attributes.at(it->second.capacity);
    const auto value=static_cast<float>(std::clamp(double(s->resources.at(key))+delta,0.,double(limit)));
    s->resources.set(it->first,value);
    return {E::none,{value,it->second.vital&&value==0}};
}
CharacterError CharacterManager::set_level(CharacterId id,uint32_t level){
    auto* s=find(id);
    if(!s)return E::invalid_id;
    auto next=*s;next.level=level;
    if(recalculate(next,*s->definition)!=E::none)return E::invalid_argument;
    *s=std::move(next);return E::none;
}
Result<CharacterManager::Snapshot> CharacterManager::capture(CharacterId id)const{
    const auto* s=find(id);
    if(!s)return {E::invalid_id};
    return {E::none,{id,s->definition->id,s->faction,s->transform,s->level,s->resources,s->modifiers}};
}
bool CharacterManager::restore(const Snapshot& saved,CharacterError* error){
    const auto finish=[error](CharacterError code){
        if(error)*error=code;
        return code==E::none;
    };
    auto it=definitions_.find(saved.definition_id);
    if(it==definitions_.end())return finish(E::unknown_template);
    const auto& d=it->second;
    if(!saved.id||indices_.contains(saved.id)||!valid_identifier(saved.faction)||!valid_transform(saved.transform)||
       saved.resources.entries().size()!=d.resources.size())return finish(E::invalid_argument);
    CharacterState next{saved.id,&d,saved.faction,saved.transform,{},{},{},saved.level,saved.modifiers};
    if(recalculate(next,d)!=E::none)return finish(E::invalid_argument);
    for(const auto& [k,v]:saved.resources.entries()){
        if(!next.resources.contains(k)||!std::isfinite(v)||v<0||v>next.resources.at(k))return finish(E::invalid_argument);
    }
    next.resources=saved.resources;
    auto created=create_with_id(saved.id,d.id);
    if(!created)return finish(created.error);
    states_.back()=std::move(next);
    return finish(E::none);
}
CharacterError CharacterManager::set_transform(CharacterId id, Transform transform) {
    auto* s = find(id);
    if (!s) return E::invalid_id;
    if (!valid_transform(transform)) return E::invalid_argument;
    if (!s->alive()) return E::invalid_state;
    s->transform = transform;
    return E::none;
}
}
