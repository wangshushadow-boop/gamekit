#include "gamekit/status_effect/effect_set.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace gamekit::status_effect {
namespace {
using Item = EffectInstance;

EffectConfig shared_rules(const EffectDefinition& d) noexcept {
    return {d.id, d.period_s, d.tags, d.policy, d.max_stacks};
}

void emit(Events* out, EventKind kind, const Item& item, double offset = 0) {
    if (out) out->push_back({kind, item.instance_id, item.definition.id, item.source, item.stacks, offset});
}

template<class Match>
std::size_t dispel(std::vector<Item>& items, Events* out, Match match) {
    if (out) {
        out->reserve(out->size() + items.size());
        for (const auto& item : items)
            if (match(item)) emit(out, EventKind::removed, item);
    }
    return std::erase_if(items, match);
}

bool valid(const Item& item) noexcept {
    const auto& d = item.definition;
    if (!d.valid() || !item.stacks || item.stacks > d.max_stacks) return false;
    const auto timer = [](double left, double duration) {
        return duration == 0 ? left == 0 : left > 0 && left <= duration;
    };
    return timer(item.remaining_s, d.duration_s) && timer(item.until_tick_s, d.period_s);
}

// 允许浮点减法在边界产生微小误差，不能让一次推进漏掉末次触发。
bool reached(double dt, double deadline) noexcept {
    return dt >= deadline || deadline - dt <= std::min(1e-12, deadline * 1e-8);
}

double elapsed(const Item& item, double dt) noexcept {
    return item.definition.duration_s > 0 && reached(dt, item.remaining_s) ? item.remaining_s : dt;
}

struct PeriodStep {
    double count;
    double next;
};

PeriodStep periods(const Item& item, double step) noexcept {
    const double period = item.definition.period_s;
    if (!period) return {};
    if (!reached(step, item.until_tick_s)) return {0, item.until_tick_s - step};
    // 以同一余量决定触发次数和下次期限，避免跨越多个周期后重复触发。
    const double past = std::max(0., step - item.until_tick_s);
    const double rest = std::fmod(past, period);
    const double count = 1 + std::round((past - rest) / period);
    return reached(rest, period) ? PeriodStep{count + 1, period} : PeriodStep{count, period - rest};
}
}

std::optional<EffectConfig> EffectSet::config(EffectId id) const noexcept {
    for (const auto& item : active_)
        if (item.definition.id == id) return shared_rules(item.definition);
    return std::nullopt;
}

bool EffectSet::validate_config(const EffectConfig& rules) const noexcept {
    bool found = false;
    for (const auto& item : active_) {
        if (item.definition.id != rules.id) continue;
        found = true;
        auto candidate = item;
        candidate.definition = rules.definition(item.definition.duration_s);
        if (!valid(candidate)) return false;

        // 切换为按来源合并时，不能隐式丢弃同来源的独立实例。
        if (item.definition.policy == StackPolicy::independent && rules.policy != StackPolicy::independent) {
            for (const auto& other : active_) {
                if (other.instance_id == item.instance_id) break;
                if (other.definition.id == rules.id && other.source == item.source) return false;
            }
        }
    }
    return found;
}

bool EffectSet::apply_config(EffectConfig rules) noexcept {
    if (!validate_config(rules)) return false;
    for (auto& item : active_)
        if (item.definition.id == rules.id) item.definition = rules.definition(item.definition.duration_s);
    return true;
}

InstanceId EffectSet::apply(const EffectDefinition& d, SourceId source, Events* events) {
    if (!d.valid()) return 0;
    for (auto& item : active_) {
        if (item.definition.id != d.id) continue;
        if (shared_rules(item.definition) != shared_rules(d)) return 0;
        if (item.source != source || d.policy == StackPolicy::independent) continue;

        auto updated = item;
        auto kind = EventKind::refreshed;
        if (d.policy == StackPolicy::replace) {
            kind = EventKind::replaced;
            updated = {item.instance_id, d, source, 1, d.duration_s, d.period_s};
        } else {
            // 刷新保留周期相位，永久效果不会被限时效果缩短。
            if (!d.duration_s || (item.remaining_s > 0 && d.duration_s > item.remaining_s)) {
                updated.definition = d;
                updated.remaining_s = d.duration_s;
            }
            if (d.policy == StackPolicy::stack && item.stacks < d.max_stacks) {
                ++updated.stacks;
                kind = EventKind::stacked;
            }
        }
        emit(events, kind, updated);
        item = updated;
        return item.instance_id;
    }
    if (next_id_ == std::numeric_limits<InstanceId>::max()) return 0;
    if (events) events->reserve(events->size() + 1);
    active_.push_back({next_id_, d, source, 1, d.duration_s, d.period_s});
    emit(events, EventKind::added, active_.back());
    return next_id_++;
}

bool EffectSet::remove(InstanceId id, Events* events) {
    return dispel(active_, events, [id](const Item& i) { return i.instance_id == id; }) != 0;
}
std::size_t EffectSet::remove_by_effect(EffectId id, Events* events) {
    return dispel(active_, events, [id](const Item& i) { return i.definition.id == id; });
}
std::size_t EffectSet::remove_by_source(SourceId source, Events* events) {
    return dispel(active_, events, [source](const Item& i) { return i.source == source; });
}
std::size_t EffectSet::remove_by_tags(Tags mask, Events* events) {
    return dispel(active_, events, [mask](const Item& i) { return (i.definition.tags & mask) != 0; });
}
void EffectSet::clear(Events* events) {
    if (!events) active_.clear();
    else dispel(active_, events, [](const Item&) { return true; });
}

bool EffectSet::advance(double dt, Events* events, EffectId paused) {
    if (!std::isfinite(dt) || dt < 0) return false;
    if (dt == 0 || active_.empty()) return true;
    const auto begin = events ? events->size() : 0;
    // 先核对单步事件量，防止极短周期导致分配失控。失败时状态和输出均不变。
    if (events) {
        std::size_t count = 0;
        for (const auto& item : active_) {
            if (item.definition.id == paused) continue;
            const auto ticks = periods(item, elapsed(item, dt)).count;
            const bool expires = item.definition.duration_s > 0 && reached(dt, item.remaining_s);
            if (ticks + expires > max_events_per_step - count) return false;
            count += static_cast<std::size_t>(ticks) + expires;
        }
        events->reserve(begin + count);
    }
    auto kept = active_.begin();
    for (auto& item : active_) {
        const auto& d = item.definition;
        if (d.id != paused) {
            const double step = elapsed(item, dt);
            const auto ticks = periods(item, step);
            if (events) {
                for (std::size_t k = 0; k < static_cast<std::size_t>(ticks.count); ++k)
                    emit(events, EventKind::tick, item, std::min({dt, step, item.until_tick_s + k * d.period_s}));
            }
            if (d.duration_s > 0 && reached(dt, item.remaining_s)) {
                emit(events, EventKind::expired, item, std::min(dt, step));
                continue;
            }
            item.until_tick_s = ticks.next;
            if (d.duration_s > 0) item.remaining_s -= step;
        }
        if (&*kept != &item) *kept = item;
        ++kept;
    }
    active_.erase(kept, active_.end());
    if (events) {
        std::sort(events->begin() + begin, events->end(), [](const EffectEvent& a, const EffectEvent& b) {
            if (a.offset_s != b.offset_s) return a.offset_s < b.offset_s;
            if (a.kind != b.kind) return a.kind == EventKind::tick;
            return a.instance_id < b.instance_id;
        });
    }
    return true;
}

const EffectInstance* EffectSet::find(InstanceId id) const noexcept {
    for (const auto& item : active_) if (item.instance_id == id) return &item;
    return nullptr;
}

bool EffectSet::contains(EffectId id) const noexcept {
    return std::ranges::any_of(active_, [id](const Item& item) { return item.definition.id == id; });
}
std::uint32_t EffectSet::stacks(InstanceId id) const noexcept {
    const auto* item = find(id);
    return item ? item->stacks : 0;
}
double EffectSet::remaining(InstanceId id) const noexcept {
    const auto* item = find(id);
    return item ? item->remaining_s : 0;
}
Tags EffectSet::tags() const noexcept {
    Tags result = 0;
    for (const auto& item : active_) result |= item.definition.tags;
    return result;
}

bool EffectSet::restore(const EffectSnapshot& snapshot) {
    if (!snapshot.next_id) return false;
    InstanceId previous = 0;
    for (const auto& item : snapshot.instances) {
        if (!valid(item) || item.instance_id <= previous || item.instance_id >= snapshot.next_id) return false;
        previous = item.instance_id;
        for (const auto& other : snapshot.instances) {
            if (other.instance_id == item.instance_id) break;
            if (other.definition.id != item.definition.id) continue;
            if (shared_rules(other.definition) != shared_rules(item.definition) ||
                (item.definition.policy != StackPolicy::independent && other.source == item.source)) return false;
        }
    }
    active_ = snapshot.instances;
    next_id_ = snapshot.next_id;
    return true;
}
}
