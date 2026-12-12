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
constexpr auto fields = std::array{
    &Attributes::max_health, &Attributes::max_stamina, &Attributes::attack,
    &Attributes::defense, &Attributes::movement_speed_mps
};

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
bool valid_attributes(const Attributes& a) {
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const float value = a.*fields[i];
        if (!std::isfinite(value) || value < (i == 0 ? 1.0f : 0.0f)) return false;
    }
    return true;
}
bool valid_modifier(const Modifier& m) {
    return valid_identifier(m.source_id) && static_cast<unsigned>(m.attribute) < fields.size() &&
        std::isfinite(m.value) && (m.operation == ModifierOperation::add ||
        (m.operation == ModifierOperation::multiply && m.value >= 0));
}
auto key(const Modifier& m) { return std::tie(m.source_id, m.attribute, m.operation); }

// 固定来源顺序，先加后乘；double 中间值防止 float 溢出。
bool calculate(const Attributes& base, std::vector<Modifier>& modifiers, Attributes& result) {
    std::sort(modifiers.begin(), modifiers.end(), [](const auto& a, const auto& b) {
        return key(a) < key(b);
    });
    for (std::size_t i = 0; i < fields.size(); ++i) {
        double sum = base.*fields[i], product = 1;
        for (const auto& m : modifiers) {
            if (static_cast<unsigned>(m.attribute) != i) continue;
            if (m.operation == ModifierOperation::add) sum += m.value;
            else product *= m.value;
            if (!std::isfinite(sum) || !std::isfinite(product)) return false;
        }
        double value = sum * product;
        if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) return false;
        result.*fields[i] = static_cast<float>(std::max(value, i == 0 ? 1.0 : 0.0));
    }
    return true;
}
float apply_delta(float current, float delta, float maximum) {
    return static_cast<float>(std::clamp(double(current) + delta, 0.0, double(maximum)));
}
}

bool valid_definition(const CharacterDefinition& d) {
    return d.schema_version == 1 && valid_identifier(d.id) && !d.name.empty() &&
           valid_identifier(d.faction) && valid_attributes(d.attributes) &&
           (d.presentation.asset_id.empty() || valid_identifier(d.presentation.asset_id));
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
    auto next=states_;
    for(auto& state:next)if(state.definition==&it->second){
        if(!calculate(d.attributes,state.modifiers,state.effective_attributes))return E::invalid_argument;
        state.health=std::min(state.health,state.effective_attributes.max_health);
        state.stamina=std::min(state.stamina,state.effective_attributes.max_stamina);
    }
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
    states_.push_back({id, &d, faction.empty() ? d.faction : std::string(faction),
                       transform, d.attributes, d.attributes.max_health, d.attributes.max_stamina, {}});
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
    return {E::none, {s->id, d.id, d.name, s->faction, d.presentation, s->transform,
                      d.attributes, s->effective_attributes, s->health, s->stamina, s->health > 0}};
}
std::vector<Result<CharacterSnapshot>> CharacterManager::get_snapshots(std::span<const CharacterId> ids) const {
    std::vector<Result<CharacterSnapshot>> snapshots;
    snapshots.reserve(ids.size());
    for (auto id : ids) snapshots.push_back(get_snapshot(id));
    return snapshots;
}
CharacterError CharacterManager::update_modifiers(CharacterState& s, std::vector<Modifier> modifiers) {
    Attributes effective;
    if (!calculate(s.definition->attributes, modifiers, effective)) return E::invalid_argument;
    s.modifiers = std::move(modifiers);
    s.effective_attributes = effective;
    s.health = std::min(s.health, effective.max_health);
    s.stamina = std::min(s.stamina, effective.max_stamina);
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
Result<HealthChange> CharacterManager::apply_health_delta(CharacterId id, float delta) {
    auto* s = find(id);
    if (!s) return {E::invalid_id};
    if (!std::isfinite(delta)) return {E::invalid_argument};
    if (s->health <= 0) return {E::invalid_state};
    s->health = apply_delta(s->health, delta, s->effective_attributes.max_health);
    return {E::none, {s->health, s->health == 0}};
}
Result<float> CharacterManager::apply_stamina_delta(CharacterId id, float delta) {
    auto* s = find(id);
    if (!s) return {E::invalid_id};
    if (!std::isfinite(delta)) return {E::invalid_argument};
    if (s->health <= 0) return {E::invalid_state};
    s->stamina = apply_delta(s->stamina, delta, s->effective_attributes.max_stamina);
    return {E::none, s->stamina};
}
CharacterError CharacterManager::set_transform(CharacterId id, Transform transform) {
    auto* s = find(id);
    if (!s) return E::invalid_id;
    if (!valid_transform(transform)) return E::invalid_argument;
    if (s->health <= 0) return E::invalid_state;
    s->transform = transform;
    return E::none;
}
}
