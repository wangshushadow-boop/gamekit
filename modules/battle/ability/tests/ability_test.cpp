#include "gamekit/ability/ability.hpp"
#include <limits>
#include <stdexcept>

using namespace gamekit::ability;
namespace {
void check(bool ok) {
    if (!ok) throw std::runtime_error("能力规则与预期不符");
}

void grants_and_activation() {
    AbilitySet a, other;
    AbilityDefinition d{"blink", {{"mana", 10}, {"energy", 2}}, 1, 2};
    check(!a.grant({d, 0}));
    check(a.grant({d, 1}) && a.grant({d, 1}) && a.grant({d, 2}));
    check(a.instances().size() == 1 && a.instances().front().sources.size() == 2);
    auto different = d;
    different.costs.front().amount = 9;
    check(!a.grant({different, 3}));
    different.costs.push_back({"mana", 1});
    check(!different.valid());

    Resource budget[]{{"mana", 10}, {"energy", 2}};
    ActivationContext ctx{1, budget, 1};
    check(a.can_activate("blink", {1, budget, 3}) == Error::not_granted);
    check(a.can_activate("blink", {}) == Error::missing_tags);
    check(a.can_activate("blink", {3, budget}) == Error::blocked);
    budget[1].available = 1;
    check(a.can_activate("blink", ctx) == Error::insufficient_resource);
    budget[1].available = 2;
    const auto plan = a.prepare_activate("blink", ctx);
    check(plan && plan.costs().size() == 2 && plan.costs()[1].amount == 2);
    check(other.grant({d, 1}));
    const auto other_plan = other.prepare_activate("blink", ctx);
    check(other.commit(plan) == Error::stale && other.commit(other_plan) == Error::none);
    check(a.revoke("blink", 1) && a.contains("blink") && !a.contains("blink", 1));
    check(a.commit(plan) == Error::stale && budget[0].available == 10);
    check(a.revoke_by_source(2) == 1 && !a.contains("blink"));
}

void shared_sources() {
    AbilitySet abilities;
    const AbilityDefinition dash{"dash", {}, 0, 0, 1, 0, 0, 2, 3};
    check(abilities.grant({dash, 1}));
    check(abilities.commit(abilities.prepare_activate("dash", {})) == Error::none);
    check(abilities.grant({dash, 2}) && abilities.revoke("dash", 1));
    check(abilities.charges("dash") == 1 && abilities.can_activate("dash", {}) == Error::cooldown);
    check(abilities.advance(1));
    const auto pending = abilities.prepare_activate("dash", {0, {}, 2});
    check(pending && abilities.advance(0.5) && abilities.commit(pending) == Error::stale);
    check(abilities.advance(1.5) && abilities.charges("dash") == 2);
}

void runtime_config() {
    AbilitySet a;
    AbilityDefinition dash{"dash", {}, 0, 0, 2, 7, 3, 2, 4};
    check(!a.config("dash") && a.apply_config(dash) == Error::not_granted);
    check(a.grant({dash, 1}) && a.grant({dash, 2}));
    const auto pending = a.prepare_activate("dash", {});
    auto updated = a.config("dash").value();
    updated.costs = {{"mana", 5}};
    check(a.validate_config(updated) == Error::none && a.config("dash") == dash);
    check(a.apply_config(updated) == Error::none && a.commit(pending) == Error::stale);
    check(a.can_activate("dash", {}) == Error::insufficient_resource);
    const Resource budget[]{{"mana", 5}};
    const auto plan = a.prepare_activate("dash", {0, budget, 2});
    auto invalid = updated;
    invalid.costs.front().amount = -1;
    check(a.apply_config(invalid) == Error::invalid_argument && a.config("dash") == updated);
    check(a.commit(plan) == Error::none && a.advance(1));

    auto saved = a.capture();
    const auto reject = [&](const AbilityDefinition& candidate) {
        check(a.validate_config(candidate) == Error::invalid_argument);
        check(a.apply_config(candidate) == Error::invalid_argument && a.capture() == saved);
    };
    invalid = updated;
    invalid.cooldown_group = 8;
    reject(invalid);
    invalid = updated;
    invalid.cooldown_s = 0;
    reject(invalid);
    invalid = updated;
    invalid.recharge_s = 2;
    reject(invalid);
    invalid = updated;
    invalid.max_charges = 1;
    reject(invalid);

    updated.cooldown_s = 5;
    updated.recharge_s = 6;
    updated.max_charges = 3;
    saved.abilities.front().definition = updated;
    check(a.apply_config(updated) == Error::none && a.capture() == saved && a.restore(saved));
    check(a.advance(3) && a.charges("dash") == 2 && a.advance(6) && a.charges("dash") == 3);
    updated.cooldown_group = 8;
    updated.max_charges = 4;
    check(a.apply_config(updated) == Error::none && a.charges("dash") == 3);
    check(a.restore(a.capture()) && a.advance(6) && a.charges("dash") == 4);
    check(a.commit(a.prepare_activate("dash", {0, budget, 1})) == Error::none);
    check(a.cooldown_remaining("dash") == 5);
}

void clocks_and_restore() {
    AbilitySet a;
    const AbilityDefinition dash{"dash", {}, 0, 0, 0.5, 7, 1, 3, 3};
    const AbilityDefinition leap{"leap", {}, 0, 0, 0, 7, 2};
    check(a.grant({dash, 1}) && a.grant({leap, 1}));
    auto first = a.prepare_activate("dash", {});
    check(a.commit(first) == Error::none && a.commit(first) == Error::stale);
    check(a.can_activate("dash", {}) == Error::cooldown && a.cooldown_remaining("dash") == 1);
    check(a.can_activate("leap", {}) == Error::shared_cooldown);
    check(a.advance(1) && a.commit(a.prepare_activate("dash", {})) == Error::none);
    check(a.advance(1) && a.commit(a.prepare_activate("dash", {})) == Error::none);
    check(a.charges("dash") == 0 && a.advance(1) && a.charges("dash") == 1);
    check(a.commit(a.prepare_activate("dash", {})) == Error::none && a.advance(1));
    check(a.can_activate("dash", {}) == Error::no_charges);
    const auto saved = a.capture();
    auto invalid = saved;
    invalid.abilities.front().recharge_remaining_s = 0;
    check(!a.restore(invalid) && a.capture() == saved);
    check(!a.advance(std::numeric_limits<double>::infinity()) && a.capture() == saved);
    check(a.advance(8) && a.charges("dash") == 3);
    const auto pending = a.prepare_activate("dash", {});
    check(a.restore(saved) && a.commit(pending) == Error::stale);
    check(a.advance(2) && a.charges("dash") == 1);
    check(a.commit(a.prepare_activate("leap", {})) == Error::none);
    check(a.revoke_by_source(1) == 2 && a.grant({dash, 2}));
    check(a.can_activate("dash", {}) == Error::shared_cooldown);
    check(a.advance(2) && a.can_activate("dash", {}) == Error::none);
}
}

int main() {
    grants_and_activation();
    shared_sources();
    runtime_config();
    clocks_and_restore();
}
