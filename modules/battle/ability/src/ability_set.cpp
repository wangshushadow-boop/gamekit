#include "gamekit/ability/ability_set.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace gamekit::ability {
namespace {
bool from(const AbilityInstance& a, SourceId source) noexcept {
    return !source || std::ranges::find(a.sources, source) != a.sources.end();
}

bool uses(const AbilitySnapshot& state, GroupId group) noexcept {
    return std::ranges::any_of(state.abilities, [group](const auto& a) {
        return a.definition.cooldown_group == group;
    });
}

void prune(AbilitySnapshot& state) {
    std::erase_if(state.abilities, [](const auto& a) { return a.sources.empty(); });
    // 撤销全部来源也不能跳过仍在计时的共享冷却。
    std::erase_if(state.shared_cooldowns, [&](const auto& row) {
        return row.second == 0 && !uses(state, row.first);
    });
}

double countdown(double value, double dt) noexcept {
    const double left = value - dt;
    return left <= std::min(1e-12, value * 1e-8) ? 0 : left;
}

void recharge(AbilityInstance& a, double dt) noexcept {
    if (!a.recharge_remaining_s) return;
    const auto left = countdown(a.recharge_remaining_s, dt);
    if (left > 0) {
        a.recharge_remaining_s = left;
        return;
    }
    const double interval = a.definition.recharge_s;
    const double extra = std::max(0., dt - a.recharge_remaining_s);
    const double remainder = std::fmod(extra, interval);
    const double next = countdown(interval, remainder);
    const double count = 1 + std::round((extra - remainder) / interval) + (next == 0);
    if (count >= a.definition.max_charges - a.charges) {
        a.charges = a.definition.max_charges;
        a.recharge_remaining_s = 0;
    } else {
        a.charges += static_cast<std::uint32_t>(count);
        a.recharge_remaining_s = next > 0 ? next : interval;
    }
}
}

const AbilityInstance* AbilitySet::find(std::string_view id) const noexcept {
    for (const auto& a : instances()) if (a.definition.id == id) return &a;
    return nullptr;
}

bool AbilitySet::grant(const AbilityGrant& grant) {
    const auto& d = grant.definition;
    if (!grant.source || !d.valid()) return false;
    for (auto& a : state_.abilities) {
        if (a.definition.id != d.id) continue;
        if (a.definition != d) return false;
        if (from(a, grant.source)) return true;
        a.sources.push_back(grant.source);
        token_.reset();
        return true;
    }
    AbilityInstance next{d, {grant.source}, 0, d.max_charges, 0};
    state_.abilities.reserve(state_.abilities.size() + 1);
    if (d.cooldown_group) state_.shared_cooldowns.try_emplace(d.cooldown_group, 0);
    state_.abilities.push_back(std::move(next));
    token_.reset();
    return true;
}

std::optional<AbilityDefinition> AbilitySet::config(std::string_view id) const {
    if (const auto* a = find(id)) return a->definition;
    return std::nullopt;
}

Error AbilitySet::validate_config(const AbilityDefinition& d) const noexcept {
    if (!d.valid()) return Error::invalid_argument;
    const auto* a = find(d.id);
    if (!a) return Error::not_granted;
    // 已启动的时钟保持剩余秒数，不能通过换组绕过冷却或通过降上限丢弃充能进度。
    const auto group = a->definition.cooldown_group;
    if ((group && group != d.cooldown_group && state_.shared_cooldowns.at(group) > 0) ||
        a->cooldown_remaining_s > d.cooldown_s || a->recharge_remaining_s > d.recharge_s ||
        a->charges > d.max_charges || (a->charges == d.max_charges && a->recharge_remaining_s > 0))
        return Error::invalid_argument;
    return Error::none;
}

Error AbilitySet::apply_config(AbilityDefinition d) {
    if (const auto error = validate_config(d); error != Error::none) return error;
    auto& a = *std::ranges::find_if(state_.abilities, [&](const auto& row) { return row.definition.id == d.id; });
    const bool regroup = a.definition.cooldown_group != d.cooldown_group;
    if (regroup && d.cooldown_group) state_.shared_cooldowns.try_emplace(d.cooldown_group, 0);
    // 满层时提高上限，从下一层开始计时，不立即补满。
    if (a.charges < d.max_charges && !a.recharge_remaining_s) a.recharge_remaining_s = d.recharge_s;
    a.definition = std::move(d);
    if (regroup) prune(state_);
    token_.reset();
    return Error::none;
}

bool AbilitySet::revoke(std::string_view id, SourceId source) {
    for (auto& a : state_.abilities) {
        if (a.definition.id != id || !std::erase(a.sources, source)) continue;
        prune(state_);
        token_.reset();
        return true;
    }
    return false;
}

std::size_t AbilitySet::revoke_by_source(SourceId source) {
    std::size_t count = 0;
    for (auto& a : state_.abilities) count += std::erase(a.sources, source);
    if (count) {
        prune(state_);
        token_.reset();
    }
    return count;
}

bool AbilitySet::contains(std::string_view id, SourceId source) const noexcept {
    const auto* a = find(id);
    return a && from(*a, source);
}

double AbilitySet::cooldown_remaining(std::string_view id) const noexcept {
    const auto* a = find(id);
    if (!a) return 0;
    const auto group = a->definition.cooldown_group;
    return std::max(a->cooldown_remaining_s, group ? state_.shared_cooldowns.at(group) : 0.);
}

std::uint32_t AbilitySet::charges(std::string_view id) const noexcept {
    const auto* a = find(id);
    return a ? a->charges : 0;
}

Error AbilitySet::can_activate(std::string_view id, const ActivationContext& context) const noexcept {
    const auto* a = find(id);
    if (!a || !from(*a, context.source)) return Error::not_granted;
    const auto& d = a->definition;
    if (const auto e = d.check_tags(context.tags); e != Error::none) return e;
    if (a->cooldown_remaining_s > 0) return Error::cooldown;
    if (d.cooldown_group && state_.shared_cooldowns.at(d.cooldown_group) > 0) return Error::shared_cooldown;
    if (d.max_charges && !a->charges) return Error::no_charges;
    for (const auto& cost : d.costs) {
        const Resource* match = nullptr;
        for (const auto& row : context.resources) {
            if (row.id != cost.resource) continue;
            if (match || !std::isfinite(row.available) || row.available < 0) return Error::invalid_argument;
            match = &row;
        }
        if (!match || match->available < cost.amount) return Error::insufficient_resource;
    }
    return Error::none;
}

ActivationPlan AbilitySet::prepare_activate(std::string_view id, const ActivationContext& context) const {
    ActivationPlan plan;
    plan.error_ = can_activate(id, context);
    if (!plan) return plan;
    plan.id_ = id;
    plan.costs_ = find(id)->definition.costs;
    if (!token_) token_ = std::make_shared<ActivationPlan::Token>();
    plan.token_ = token_;
    return plan;
}

Error AbilitySet::commit(const ActivationPlan& plan) noexcept {
    if (!plan || !token_ || plan.token_ != token_) return Error::stale;
    for (auto& a : state_.abilities) {
        const auto& d = a.definition;
        if (d.id != plan.id_) continue;
        a.cooldown_remaining_s = d.cooldown_s;
        if (d.cooldown_group) state_.shared_cooldowns.at(d.cooldown_group) = d.shared_cooldown_s;
        if (d.max_charges) {
            // 消耗第二层时保留已经经过的恢复进度。
            if (a.charges == d.max_charges) a.recharge_remaining_s = d.recharge_s;
            --a.charges;
        }
        token_.reset();
        return Error::none;
    }
    return Error::stale;
}

bool AbilitySet::advance(double dt) noexcept {
    if (!std::isfinite(dt) || dt < 0) return false;
    if (dt == 0) return true;
    token_.reset();
    for (auto& a : state_.abilities) {
        a.cooldown_remaining_s = countdown(a.cooldown_remaining_s, dt);
        recharge(a, dt);
    }
    auto& groups = state_.shared_cooldowns;
    for (auto it = groups.begin(); it != groups.end();) {
        auto& left = it->second;
        if (!left) {
            ++it;
            continue;
        }
        left = countdown(left, dt);
        if (!left && !uses(state_, it->first))
            it = groups.erase(it);
        else
            ++it;
    }
    return true;
}

bool AbilitySet::restore(const AbilitySnapshot& snapshot) {
    for (const auto& [group, left] : snapshot.shared_cooldowns)
        if (!group || !std::isfinite(left) || left < 0 || (!left && !uses(snapshot, group))) return false;
    for (std::size_t i = 0; i < snapshot.abilities.size(); ++i) {
        const auto& a = snapshot.abilities[i];
        const auto& d = a.definition;
        if (!d.valid() || a.sources.empty() || a.charges > d.max_charges ||
            !std::isfinite(a.cooldown_remaining_s) || a.cooldown_remaining_s < 0 || a.cooldown_remaining_s > d.cooldown_s ||
            !std::isfinite(a.recharge_remaining_s) || a.recharge_remaining_s < 0 || a.recharge_remaining_s > d.recharge_s ||
            (a.charges < d.max_charges) != (a.recharge_remaining_s > 0) ||
            (d.cooldown_group && !snapshot.shared_cooldowns.contains(d.cooldown_group))) return false;
        for (std::size_t j = 0; j < i; ++j)
            if (snapshot.abilities[j].definition.id == d.id) return false;
        for (const auto source : a.sources)
            if (!source || std::ranges::count(a.sources, source) != 1) return false;
    }
    auto next = snapshot;
    state_ = std::move(next);
    token_.reset();
    return true;
}
}
