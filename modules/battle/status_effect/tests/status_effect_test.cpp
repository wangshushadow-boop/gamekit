#include "gamekit/status_effect/status_effect.hpp"
#include <cmath>
#include <iostream>
#include <limits>

using namespace gamekit::status_effect;

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    EffectSet a, b;
    Events events;
    EffectDefinition pulse{1, .3, .1, 1, StackPolicy::stack, 2};
    const auto id = a.apply(pulse, 7, &events);
    CHECK(id && a.apply(pulse, 7, &events) == id && a.stacks(id) == 2);
    CHECK(a.apply(pulse, 7, &events) == id && a.stacks(id) == 2);
    CHECK(events.size() == 3 && events[0].kind == EventKind::added &&
          events[1].kind == EventKind::stacked && events[2].kind == EventKind::refreshed);
    CHECK(!b.contains(1) && a.tags() == 1);
    const auto other = a.apply(pulse, 9);
    CHECK(other && other != id && a.stacks(other) == 1);
    CHECK(a.remove_by_source(9) == 1 && a.tags() == 1);
    CHECK(a.advance(.05) && a.apply(pulse, 7) == id);
    const auto saved = a.capture();
    CHECK(b.restore(saved));
    events.clear();
    CHECK(a.advance(1, &events));
    CHECK(events.size() == 4 && events[0].kind == EventKind::tick && events[0].stacks == 2);
    CHECK(std::abs(events[0].offset_s - .05) < 1e-10 && events[3].kind == EventKind::expired);
    CHECK(!a.contains(1) && b.contains(1) && b.remaining(id) == .3);
    Events replay;
    CHECK(b.advance(1, &replay) && replay.size() == events.size());
    for (std::size_t i = 0; i < events.size(); ++i)
        CHECK(events[i].offset_s == replay[i].offset_s && events[i].kind == replay[i].kind);

    // 同一时刻先结算所有周期，再按实例编号过期。
    const EffectDefinition independent{2, .3, .1, 2, StackPolicy::independent};
    const auto first = a.apply(independent);
    const auto second = a.apply(independent);
    CHECK(first && second > first);
    const auto duplicates = a.capture();
    auto merged = a.config(2);
    CHECK(merged);
    merged->policy = StackPolicy::refresh;
    CHECK(!a.validate_config(*merged) && !a.apply_config(*merged) && a.capture() == duplicates);
    events.clear();
    CHECK(a.advance(.3, &events) && events.size() == 8);
    CHECK(events[4].kind == EventKind::tick && events[5].kind == EventKind::tick);
    CHECK(events[6].kind == EventKind::expired && events[6].instance_id == first);
    CHECK(events[7].instance_id == second && events[7].kind == EventKind::expired);

    const auto shield = a.apply({3, 2, 0, 4});
    CHECK(a.apply({3, 1, 0, 4}) == shield && a.remaining(shield) == 2);
    CHECK(a.apply({3, 0, 0, 4}) == shield && a.advance(100) && a.contains(3));
    const auto stun = a.apply({4, 2, 0, 8, StackPolicy::replace});
    CHECK(a.apply({4, 1, 0, 8, StackPolicy::replace}) == stun && a.remaining(stun) == 1);
    CHECK(a.advance(1, nullptr, 4) && a.remaining(stun) == 1 && a.tags() == 12);
    CHECK(a.remove_by_tags(4, &events) == 1 && events.back().kind == EventKind::removed && a.tags() == 8);
    CHECK(a.remove(stun) && !a.remove(stun) && !a.tags());

    CHECK(a.restore(saved));
    auto broken = saved;
    broken.instances.front().until_tick_s = 0;
    CHECK(!a.restore(broken));
    broken = saved;
    broken.next_id = id;
    CHECK(!a.restore(broken));
    broken = saved;
    broken.instances.push_back(broken.instances.front());
    CHECK(!a.restore(broken));
    CHECK(a.capture() == saved);
    CHECK(!a.apply({}) && !a.apply({1, 2}) && !a.apply({2, -1}));
    CHECK(!a.advance(-1) && !a.advance(std::numeric_limits<double>::infinity()));
    events.clear();
    CHECK(a.apply({5, 0, .000001}));
    CHECK(!a.advance(1, &events) && events.empty() && a.remaining(id) == .3);
    CHECK(a.remove_by_effect(5) == 1 && a.stacks(id) == 2);
    a.clear(&events);
    CHECK(!a.tags() && events.size() == 1 && events[0].instance_id == id);

    // 同一效果的来源和时长各自独立，调参须保留每个实例的倒计时和层数。
    EffectSet effects;
    const EffectDefinition aura{6, 4, 1, 2, StackPolicy::stack, 3};
    const auto short_id = effects.apply(aura, 7);
    CHECK(short_id && effects.advance(.5));
    auto permanent = aura;
    permanent.duration_s = 0;
    const auto long_id = effects.apply(permanent, 8);
    CHECK(long_id && effects.apply(permanent, 8) == long_id && effects.apply(permanent, 8) == long_id);
    CHECK(effects.apply({7, 0, 0, 1}));
    const auto before = effects.capture();
    auto rules = effects.config(6);
    CHECK(rules && !effects.config(99));
    rules->tags = 4;
    rules->max_stacks = 2;
    CHECK(!effects.validate_config(*rules) && !effects.apply_config(*rules));
    rules->max_stacks = 5;
    rules->period_s = .75;
    CHECK(!effects.validate_config(*rules) && !effects.apply_config(*rules));
    rules->period_s = std::numeric_limits<double>::infinity();
    CHECK(!effects.validate_config(*rules) && !effects.apply_config(*rules));
    rules->period_s = 2;
    CHECK(effects.validate_config(*rules) && effects.capture() == before);
    CHECK(effects.apply_config(*rules) && effects.config(6) == rules && effects.tags() == 5);
    auto expected = before;
    expected.instances[0].definition = rules->definition(4);
    expected.instances[1].definition = rules->definition(0);
    CHECK(effects.capture() == expected && b.restore(expected));
    events.clear();
    CHECK(effects.advance(2.5, &events) && events.size() == 3);
    CHECK(events[0].offset_s == .5 && events[1].offset_s == 1 && events[2].offset_s == 2.5);
    CHECK(!effects.apply(aura, 7) && effects.apply(rules->definition(0), 8) == long_id);
    CHECK(effects.stacks(long_id) == 4);
    rules->id = 99;
    CHECK(!effects.validate_config(*rules) && !effects.apply_config(*rules));
}
