#include "gamekit/action/action.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while (false)
using namespace gamekit::action;

namespace {
struct Intent { unsigned id, target; };
constexpr Tags alive = 1, grounded = 2, stunned = 4, poisoned = 8;
constexpr Tags ready = alive | grounded;
constexpr Policy attack{60, ready, stunned}, evade{80, ready, stunned};

void lifecycle() {
    ActionGroups<Intent> actions;
    const auto& clock = actions.timeline(0);
    static_assert(std::is_same_v<decltype(actions.timeline(0)), const Timeline&>);
    CHECK(!actions.start(0, 1, .56, attack, alive));
    CHECK(!actions.start(0, 1, .56, attack, ready | stunned));
    CHECK(actions.start(0, 1, .56, attack, ready | poisoned, 8));
    CHECK(!actions.start(0, 2, .4, evade, ready));
    CHECK(clock.serial() == 1);
    actions.advance(0, .2, true);
    CHECK(clock.elapsed() == 0);
    actions.advance(0, .26);
    constexpr std::array<CancelWindow, 2> windows{{{1, 0, .28}, {2, .26, .56}}};
    CHECK(cancel_mask(clock.elapsed(), windows) == 3);
    constexpr std::array<CancelWindow, 3> revised{{
        {4, .26, .56}, {8, -.1, .56}, {16, 0, std::numeric_limits<double>::infinity()}}};
    CHECK(cancel_mask(clock.elapsed(), revised) == 4);
    actions.advance(0, .02);
    CHECK(cancel_mask(clock.elapsed(), windows) == 2);
    CHECK(!actions.finish(0));
    CHECK(actions.offer(0, {1, 42}, attack.priority));
    CHECK(!actions.offer(0, {1, 43}, attack.priority));
    CHECK(actions.peek(0)->payload.target == 42);
    CHECK(actions.offer(0, {2, 7}, evade.priority));
    CHECK(!actions.offer(0, {1, 44}, attack.priority));
    CHECK(!actions.offer(0, {2, 8}, evade.priority));
    actions.advance(0, 1);
    CHECK(clock.complete() && clock.progress() == 1 && actions.granted_tags() == 0);
    CHECK(!actions.can_start(0, 2, .4, evade, ready));
    CHECK(actions.finish(0));
    const auto next = actions.take(0);
    CHECK(next && next->id == 2 && next->target == 7 && !actions.peek(0));
    CHECK(actions.start(0, next->id, .4, evade, ready));
    CHECK(clock.serial() == 2);
    actions.advance(0, .1);
    actions.cancel(0);
    CHECK(!clock.active() && clock.remaining() == 0);
    CHECK(actions.offer(0, {1, 2}, attack.priority));
    actions.reset();
    CHECK(!actions.peek(0) && !clock.active() && clock.serial() == 2);
}

void admission() {
    ActionGroups<Intent, 2> actions;
    auto config = actions.config();
    CHECK(config.exclude(0, 1) && actions.apply_config(config));
    constexpr Policy restricted{60, ready, poisoned};
    constexpr Policy impossible{60, ready, grounded};
    CHECK(actions.decide(0, attack, ready | poisoned) == Admission::start);
    CHECK(actions.decide(0, restricted, ready | poisoned) == Admission::reject);
    CHECK(actions.decide(0, impossible, ready, false, BufferMode::when_blocked) == Admission::reject);
    CHECK(attack.decide(ready, static_cast<Conflict>(99)) == Admission::reject);
    CHECK(attack.decide(ready, Conflict::occupied, static_cast<BufferMode>(99)) == Admission::reject);
    CHECK(actions.decide(0, attack, ready) == Admission::start);
    CHECK(actions.start(0, 1, 1, attack, ready));
    CHECK(actions.decide(0, evade, ready) == Admission::reject);
    CHECK(actions.decide(0, evade, ready, false, BufferMode::on_conflict) == Admission::buffer);
    CHECK(actions.decide(0, evade, ready, true) == Admission::interrupt);
    CHECK(actions.decide(0, evade, alive, true, BufferMode::on_conflict) == Admission::reject);
    CHECK(actions.decide(0, evade, alive, true, BufferMode::when_blocked) == Admission::buffer);
    CHECK(actions.decide(1, evade, ready, true) == Admission::reject);
    CHECK(actions.decide(2, evade, ready, true, BufferMode::when_blocked) == Admission::reject);
    CHECK(actions.timeline(0).id() == 1);
}

void reconfigure() {
    ActionGroups<Intent, 3> actions;
    CHECK(actions.start(0, 1, 1, attack, ready, 8));
    actions.advance(0, .25);
    CHECK(actions.offer(1, {2, 7}, evade.priority));
    auto config = actions.config();
    CHECK(!config.exclude(1, 1) && !config.exclude(1, 3));
    CHECK(config.exclude(0, 1) && actions.validate_config(config));
    CHECK(actions.can_start(1, 2, 1, evade, ready));
    CHECK(actions.apply_config(config));
    CHECK(actions.config().excludes(1, 0));
    CHECK(!actions.can_start(1, 2, 1, evade, ready));
    CHECK(actions.start(2, 3, 2, {}, 0, 16));

    // 同批变更中任意一项与活动组冲突，原有互斥和实例均保留。
    CHECK(config.exclude(0, 1, false) && config.exclude(2, 0));
    CHECK(!actions.validate_config(config) && !actions.apply_config(config));
    CHECK(!actions.can_start(1, 2, 1, evade, ready));
    CHECK(actions.timeline(0).serial() == 1 && actions.timeline(0).elapsed() == .25);
    CHECK(actions.granted_tags() == 24 && actions.peek(1) && actions.peek(1)->payload.target == 7);
    actions.cancel(2);
    CHECK(actions.apply_config(config));
    CHECK(!actions.can_start(2, 3, 2, {}, 0));
    CHECK(actions.start(1, 2, 1, evade, ready));
}

void snapshots() {
    ActionGroups<Intent, 3> actions, restored;
    auto config = actions.config();
    CHECK(config.exclude(0, 1) && actions.apply_config(config) && restored.apply_config(config));
    CHECK(actions.start(0, 1, 1, attack, ready, 8));
    CHECK(!actions.start(1, 2, 1, evade, ready));
    CHECK(actions.start(2, 3, 2, {}, 0, 16) && actions.granted_tags() == 24);
    auto point = actions.timeline(0).capture();
    actions.advance(0, .25);
    CHECK(actions.rewind(0, point) && actions.timeline(0).elapsed() == 0);
    ++point.serial;
    CHECK(!actions.rewind(0, point));
    actions.advance(0, .25);
    CHECK(actions.offer(0, {2, 7}, 80));
    const auto saved = actions.capture();
    CHECK(restored.restore(saved) && restored.granted_tags() == 24);
    auto invalid = saved;
    invalid[1] = saved[0];
    CHECK(!restored.restore(invalid));
    invalid = saved;
    invalid[0].timeline.elapsed = .5;
    invalid[2].timeline.elapsed = -.01;
    CHECK(!restored.restore(invalid) && restored.timeline(0).elapsed() == .25);
    invalid = saved;
    invalid[1].grants = 4;
    CHECK(!restored.restore(invalid));
    CHECK(restored.take(0)->target == 7);
    restored.cancel(0);
    CHECK(restored.granted_tags() == 16 && restored.start(1, 2, 1, evade, ready));
    CHECK(!restored.start(3, 2, 1, {}, 0));
    restored.cancel(1);
    CHECK(!restored.start(0, 1, std::numeric_limits<double>::infinity(), {}, 0));
    CHECK(actions.peek(0) && actions.timeline(0).active());
}
}

int main() {
    // 最后一条合法序号仍能执行，耗尽后拒绝重用旧序号。
    Timeline clock;
    const auto last=std::numeric_limits<std::uint64_t>::max();
    CHECK(clock.restore({0,last-1,0,0}) && clock.start(1,1));
    clock.advance(std::numeric_limits<double>::quiet_NaN());
    CHECK(clock.serial()==last && clock.elapsed()==0);
    clock.advance(2);
    CHECK(clock.finish() && !clock.start(1,1) && clock.serial()==last);
    lifecycle();
    admission();
    reconfigure();
    snapshots();
}
