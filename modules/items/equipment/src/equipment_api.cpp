#include "gamekit/equipment/equipment_api.h"
#include "gamekit/equipment/equipment_manager.hpp"
#ifdef GAMEKIT_EQUIPMENT_YAML
#include "gamekit/equipment/equipment_yaml_api.h"
#include "gamekit/equipment/template_loader.hpp"
#endif
#include <utility>

using namespace gamekit::equipment;
struct gear_context { EquipmentManager manager; };

namespace {
template<class F>
int32_t guard(gear_context* c, F fn) noexcept {
    if (!c) return GEAR_INVALID_ARGUMENT;
    try { return static_cast<int32_t>(fn(c->manager)); }
    catch (...) { return GEAR_INTERNAL_ERROR; }
}

int32_t put(gear_context* c, uint64_t owner, uint32_t slot, Operation op, uint64_t item, const char* key) {
    if (!key) return GEAR_INVALID_ARGUMENT;
    return guard(c, [&](auto& g) { return g.change(owner, slot, op, {item, key}); });
}
}

extern "C" {
gear_context* gear_create(void) {
    try { return new gear_context; }
    catch (...) { return nullptr; }
}

void gear_destroy(gear_context* c) { delete c; }

int32_t gear_configure(gear_context* c, const gear_slot* slots, uint32_t count) {
    if (!slots || !count) return GEAR_INVALID_ARGUMENT;
    return guard(c, [&](auto& g) {
        Layout layout;
        for (uint32_t i = 0; i < count; ++i) {
            const auto& slot = slots[i];
            if (!slot.name || !slot.categories || !slot.category_count) return EquipmentError::invalid_argument;
            auto& entry = layout.emplace_back();
            entry.name = slot.name;
            for (uint32_t k = 0; k < slot.category_count; ++k) {
                if (!slot.categories[k]) return EquipmentError::invalid_argument;
                entry.categories.emplace_back(slot.categories[k]);
            }
        }
        return g.apply_config(std::move(layout));
    });
}

int32_t gear_register_template(gear_context* c, const gear_definition* d, const char* category) {
    if (!d || !category || !d->id || !d->item_definition_id || !d->slot ||
        (d->modifier_count && !d->modifiers)) return GEAR_INVALID_ARGUMENT;
    return guard(c, [&](auto& g) {
        EquipmentDefinition entry{1, d->id, d->item_definition_id, d->slot, {}};
        for (uint32_t i = 0; i < d->modifier_count; ++i) {
            const auto& m = d->modifiers[i];
            if (!m.attribute || m.operation > GEAR_MULTIPLY) return EquipmentError::invalid_argument;
            entry.modifiers.push_back({m.attribute, static_cast<ModifierOperation>(m.operation), m.value});
        }
        return g.register_template(std::move(entry), category);
    });
}

#ifdef GAMEKIT_EQUIPMENT_YAML
int32_t gear_load_layout(gear_context* c, const char* path) {
    if (!path || !*path) return GEAR_INVALID_ARGUMENT;
    return guard(c, [&](auto& g) {
        auto rules = load_layout(std::filesystem::u8path(path));
        return rules ? g.apply_config(std::move(rules.value)) : rules.error;
    });
}

int32_t gear_load_template(gear_context* c, const char* path, const char* category) {
    if (!path || !*path || !category) return GEAR_INVALID_ARGUMENT;
    return guard(c, [&](auto& g) {
        auto d = load_template(std::filesystem::u8path(path));
        return d ? g.register_template(std::move(d.value), category) : d.error;
    });
}
#endif

int32_t gear_attach(gear_context* c, uint64_t owner) {
    return guard(c, [&](auto& g) { return g.attach(owner); });
}

int32_t gear_detach(gear_context* c, uint64_t owner) {
    return guard(c, [&](auto& g) { return g.detach(owner); });
}

int32_t gear_equip(gear_context* c, uint64_t owner, uint32_t slot, uint64_t item, const char* key) {
    return put(c, owner, slot, Operation::equip, item, key);
}

int32_t gear_swap(gear_context* c, uint64_t owner, uint32_t slot, uint64_t item, const char* key) {
    return put(c, owner, slot, Operation::swap, item, key);
}

int32_t gear_unequip(gear_context* c, uint64_t owner, uint32_t slot) {
    return guard(c, [&](auto& g) { return g.change(owner, slot, Operation::unequip); });
}

int32_t gear_get(const gear_context* c, uint64_t owner, uint32_t slot, uint64_t* item) {
    if (!c || !item) return GEAR_INVALID_ARGUMENT;
    const auto row = c->manager.get_loadout(owner);
    if (row.empty()) return GEAR_NOT_ATTACHED;
    if (slot >= row.size()) return GEAR_INVALID_ARGUMENT;
    *item = row[slot].item;
    return GEAR_OK;
}
}
