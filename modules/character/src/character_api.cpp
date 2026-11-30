#include "gamekit/character/character_api.h"
#include "gamekit/character/character_manager.hpp"
#include "gamekit/character/template_loader.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <utility>

using namespace gamekit::character;
struct character_context { CharacterManager manager; };

static_assert(sizeof(character_snapshot) == 80);
static_assert(offsetof(character_snapshot, id) == 0);
static_assert(offsetof(character_snapshot, transform) == 8);
static_assert(offsetof(character_snapshot, base_attributes) == 24);
static_assert(offsetof(character_snapshot, effective_attributes) == 44);
static_assert(offsetof(character_snapshot, health) == 64);
static_assert(offsetof(character_snapshot, stamina) == 68);
static_assert(offsetof(character_snapshot, alive) == 72);
static_assert(offsetof(character_snapshot, error) == 76);

namespace {
character_error code(CharacterError e) {
    switch (e) {
        case CharacterError::none: return CHARACTER_OK;
        case CharacterError::invalid_id: return CHARACTER_INVALID_ID;
        case CharacterError::unknown_template: return CHARACTER_UNKNOWN_TEMPLATE;
        case CharacterError::invalid_argument: return CHARACTER_INVALID_ARGUMENT;
        case CharacterError::duplicate_template: return CHARACTER_DUPLICATE_TEMPLATE;
        case CharacterError::id_exhausted: return CHARACTER_ID_EXHAUSTED;
        case CharacterError::invalid_state: return CHARACTER_INVALID_STATE;
        case CharacterError::parse_error: return CHARACTER_PARSE_ERROR;
        case CharacterError::io_error: return CHARACTER_IO_ERROR;
    }
    return CHARACTER_INTERNAL_ERROR;
}
// 不允许 C++ 异常穿过 C ABI。
template<class F> character_error guard(F&& fn) {
    try { return fn(); }
    catch (...) { return CHARACTER_INTERNAL_ERROR; }
}
character_attributes attributes(const Attributes& a) {
    return {a.max_health, a.max_stamina, a.attack, a.defense, a.movement_speed_mps};
}
}

extern "C" {
character_context* character_create_context(void) {
    try { return new character_context; }
    catch (...) { return nullptr; }
}
void character_destroy_context(character_context* context) { delete context; }

character_error character_load_template(character_context* c, const char* path) {
    if (!c || !path || !*path) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] {
        auto d = load_template(std::filesystem::u8path(path));
        return d ? code(c->manager.register_template(std::move(d.value))) : code(d.error);
    });
}
character_error character_create(character_context* c, const char* definition_id,
    const char* faction, float x, float y, float z, float yaw_rad, character_id* out_id) {
    if (!c || !definition_id || !out_id) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] {
        auto result = c->manager.create(definition_id, faction ? faction : "", {x,y,z,yaw_rad});
        if (result) *out_id = result.value;
        return code(result.error);
    });
}
character_error character_create_batch(character_context* c, const char* definition_id,
    uint32_t count, character_id* out_ids) {
    if (!c || !definition_id || (count && !out_ids)) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] {
        auto result = c->manager.create_batch(definition_id, count);
        if (result && count) std::copy(result.value.begin(), result.value.end(), out_ids);
        return code(result.error);
    });
}
character_error character_destroy(character_context* c, character_id id) {
    if (!c) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] { return code(c->manager.destroy(id)); });
}
uint64_t character_get_count(const character_context* c) {
    return c ? c->manager.size() : 0;
}
uint32_t character_get_snapshot_stride(void) { return sizeof(character_snapshot); }

character_error character_get_snapshots(const character_context* c, const character_id* ids,
    uint32_t count, character_snapshot* out) {
    if (!c || (count && (!ids || !out))) return CHARACTER_INVALID_ARGUMENT;
    if (!count) return CHARACTER_OK;
    return guard([&] {
        auto snapshots = c->manager.get_snapshots({ids, count});
        for (uint32_t i = 0; i < count; ++i) {
            const auto& result = snapshots[i];
            character_snapshot row{};
            row.id = ids[i];
            row.error = code(result.error);
            if (result) {
                const auto& s = result.value;
                row.transform = {s.transform.x,s.transform.y,s.transform.z,s.transform.yaw_rad};
                row.base_attributes = attributes(s.base_attributes);
                row.effective_attributes = attributes(s.effective_attributes);
                row.health = s.health;
                row.stamina = s.stamina;
                row.alive = s.alive ? 1u : 0u;
            }
            out[i] = row;
        }
        return static_cast<character_error>(CHARACTER_OK);
    });
}
character_error character_apply_health_delta(character_context* c, character_id id,
    float delta, uint32_t* out_died) {
    if (!c) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] {
        auto result = c->manager.apply_health_delta(id, delta);
        if (result && out_died) *out_died = result.value.died ? 1u : 0u;
        return code(result.error);
    });
}
character_error character_apply_stamina_delta(character_context* c, character_id id, float delta) {
    if (!c) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] { return code(c->manager.apply_stamina_delta(id, delta).error); });
}
character_error character_set_modifier(character_context* c, character_id id, const char* source_id,
    uint32_t attribute, uint32_t operation, float value) {
    if (!c || !source_id || attribute > CHARACTER_MOVEMENT_SPEED_MPS || operation > CHARACTER_MULTIPLY)
        return CHARACTER_INVALID_ARGUMENT;
    // 显式映射，公共枚举不依赖 C++ 内部枚举顺序。
    constexpr Attribute attrs[] = {Attribute::max_health, Attribute::max_stamina,
        Attribute::attack, Attribute::defense, Attribute::movement_speed_mps};
    const auto op = operation == CHARACTER_ADD ? ModifierOperation::add : ModifierOperation::multiply;
    return guard([&] { return code(c->manager.set_modifier(id, {source_id, attrs[attribute], op, value})); });
}
character_error character_remove_modifiers(character_context* c, character_id id, const char* source_id) {
    if (!c || !source_id) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] { return code(c->manager.remove_modifiers(id, source_id)); });
}
character_error character_set_transform(character_context* c, character_id id,
    float x, float y, float z, float yaw_rad) {
    if (!c) return CHARACTER_INVALID_ARGUMENT;
    return guard([&] { return code(c->manager.set_transform(id, {x,y,z,yaw_rad})); });
}
}

namespace gamekit::character {
CharacterManager* context_manager(::character_context* context) noexcept {
    return context ? &context->manager : nullptr;
}
}
