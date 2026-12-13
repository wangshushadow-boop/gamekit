#include "gamekit/combat/combat.hpp"
#include <cstddef>

using namespace gamekit::combat;

// WASM 按固定偏移读写这三种布局。
static_assert(sizeof(combat_rule) == 48 && offsetof(combat_rule, mitigation) == 36);
static_assert(sizeof(combat_attack_input) == 48 && offsetof(combat_attack_input, damage) == 20 &&
              offsetof(combat_attack_input, defense) == 28);
static_assert(sizeof(combat_attack_result) == 28 && offsetof(combat_attack_result, final_damage) == 24);

extern "C" {
combat_error combat_calculate_hit(const combat_rule* rule, const combat_hit_input* input, uint32_t* out) {
    if (!rule || !input || !out) return COMBAT_INVALID_ARGUMENT;
    return calculate_hit(*rule, *input, *out);
}

combat_error combat_calculate_damage(const combat_rule* rule, const combat_damage_input* input, combat_damage_result* out) {
    if (!rule || !input || !out) return COMBAT_INVALID_ARGUMENT;
    return calculate_damage(*rule, *input, *out);
}

combat_error combat_calculate_defense(const combat_rule* rule, float raw, const combat_defense_input* input,
                                      combat_defense_result* out) {
    if (!rule || !input || !out) return COMBAT_INVALID_ARGUMENT;
    return calculate_defense(*rule, raw, *input, *out);
}

combat_error combat_resolve_attack(const combat_rule* rule, const combat_attack_input* input, combat_attack_result* out) {
    if (!rule || !input || !out) return COMBAT_INVALID_ARGUMENT;
    return resolve_attack(*rule, *input, *out);
}

combat_error combat_resolve_attacks(const combat_rule* rule, const combat_attack_input* inputs, uint32_t count,
                                    combat_attack_result* out) {
    if (!rule || (count && (!inputs || !out))) return COMBAT_INVALID_ARGUMENT;
    if (!count) return resolve_attacks(*rule, {}, {});
    return resolve_attacks(*rule, {inputs, count}, {out, count});
}

uint32_t combat_get_attack_input_stride(void) { return sizeof(combat_attack_input); }
uint32_t combat_get_attack_result_stride(void) { return sizeof(combat_attack_result); }
}
