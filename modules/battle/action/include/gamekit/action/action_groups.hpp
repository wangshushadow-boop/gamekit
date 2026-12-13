#pragma once

#include "gamekit/action/policy.hpp"
#include "gamekit/action/priority_buffer.hpp"
#include "gamekit/action/timeline.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <utility>

namespace gamekit::action {
template<class Intent, std::size_t N = 1>
class ActionGroups {
    static_assert(N >= 1 && N <= 64);
    static_assert(std::is_nothrow_move_constructible_v<Intent> && std::is_nothrow_move_assignable_v<Intent>);

public:
    using Entry = typename PriorityBuffer<Intent>::Entry;
    struct SlotSnapshot {
        Timeline::Snapshot timeline;
        Tags grants = 0;
        std::optional<Entry> buffered;
    };
    using Snapshot = std::array<SlotSnapshot, N>;

    class Config {
    public:
        // 在配置副本上成对更新，始终保持对称且无自指。
        [[nodiscard]] bool exclude(std::size_t a, std::size_t b, bool enabled = true) noexcept {
            if (a >= N || b >= N || a == b) return false;
            if (enabled) {
                conflicts_[a] |= bit(b);
                conflicts_[b] |= bit(a);
            } else {
                conflicts_[a] &= ~bit(b);
                conflicts_[b] &= ~bit(a);
            }
            return true;
        }

        [[nodiscard]] bool excludes(std::size_t a, std::size_t b) const noexcept {
            return a < N && b < N && (conflicts_[a] & bit(b));
        }

    private:
        friend class ActionGroups;
        std::array<std::uint64_t, N> conflicts_{};
    };

    [[nodiscard]] Config config() const noexcept { return config_; }

    [[nodiscard]] bool validate_config(const Config& candidate) const noexcept {
        std::uint64_t occupied = 0;
        for (std::size_t i = 0; i < N; ++i) {
            if (!slots_[i].timeline.active()) continue;
            if (candidate.conflicts_[i] & occupied) return false;
            occupied |= bit(i);
        }
        return true;
    }

    [[nodiscard]] bool apply_config(Config candidate) noexcept {
        if (!validate_config(candidate)) return false;
        config_ = candidate;
        return true;
    }

    [[nodiscard]] const Timeline& timeline(std::size_t group) const { return slots_.at(group).timeline; }

    // 允许打断只对本组生效，跨组冲突必须等待另一组主动释放。
    [[nodiscard]] Admission decide(std::size_t group, const Policy& policy, Tags tags,
                                   bool interruptible = false, BufferMode buffer = BufferMode::never) const noexcept {
        if (group >= N) return Admission::reject;
        for (std::size_t i = 0; i < N; ++i) {
            if (config_.excludes(group, i) && slots_[i].timeline.active())
                return policy.decide(tags, Conflict::occupied, buffer);
        }
        auto conflict = Conflict::none;
        if (slots_[group].timeline.active())
            conflict = interruptible ? Conflict::interruptible : Conflict::occupied;
        return policy.decide(tags, conflict, buffer);
    }

    [[nodiscard]] bool can_start(std::size_t group, ActionId action, double duration,
                                 const Policy& policy, Tags tags) const noexcept {
        return decide(group, policy, tags) == Admission::start &&
               slots_[group].timeline.can_start(action, duration);
    }

    bool start(std::size_t group, ActionId action, double duration, const Policy& policy,
               Tags tags, Tags grants = 0) noexcept {
        if (decide(group, policy, tags) != Admission::start) return false;
        auto& slot = slots_[group];
        if (!slot.timeline.start(action, duration)) return false;
        slot.grants = grants;
        return true;
    }

    void advance(std::size_t group, double dt, bool paused = false) noexcept {
        if (group < N) slots_[group].timeline.advance(dt, paused);
    }

    bool finish(std::size_t group) noexcept {
        if (group >= N || !slots_[group].timeline.finish()) return false;
        slots_[group].grants = 0;
        return true;
    }

    void cancel(std::size_t group) noexcept {
        if (group >= N) return;
        slots_[group].timeline.cancel();
        slots_[group].grants = 0;
    }

    bool rewind(std::size_t group, Timeline::Snapshot point) noexcept {
        return group < N && slots_[group].timeline.rewind(point);
    }

    [[nodiscard]] Tags granted_tags() const noexcept {
        Tags result = 0;
        for (const auto& slot : slots_)
            if (slot.timeline.active() && !slot.timeline.complete()) result |= slot.grants;
        return result;
    }

    bool offer(std::size_t group, Intent intent, Priority priority) {
        return group < N && slots_[group].buffer.offer(std::move(intent), priority);
    }

    [[nodiscard]] const Entry* peek(std::size_t group) const noexcept {
        return group < N ? slots_[group].buffer.peek() : nullptr;
    }

    std::optional<Intent> take(std::size_t group) {
        if (group >= N) return std::nullopt;
        return slots_[group].buffer.take();
    }

    void clear_buffer(std::size_t group) noexcept {
        if (group < N) slots_[group].buffer.clear();
    }

    void reset() noexcept {
        for (std::size_t i = 0; i < N; ++i) {
            cancel(i);
            clear_buffer(i);
        }
    }

    [[nodiscard]] Snapshot capture() const {
        Snapshot result{};
        for (std::size_t i = 0; i < N; ++i) {
            result[i].timeline = slots_[i].timeline.capture();
            result[i].grants = slots_[i].grants;
            if (const auto* entry = peek(i)) result[i].buffered.emplace(*entry);
        }
        return result;
    }

    // 互斥关系属于宿主配置。全部校验和意图复制成功后一次性替换状态。
    bool restore(const Snapshot& data) {
        std::array<Slot, N> next{};
        std::uint64_t occupied = 0;
        for (std::size_t i = 0; i < N; ++i) {
            const auto& row = data[i];
            auto& slot = next[i];
            if (!slot.timeline.restore(row.timeline)) return false;
            if (slot.timeline.active()) {
                if (config_.conflicts_[i] & occupied) return false;
                occupied |= bit(i);
                slot.grants = row.grants;
            } else if (row.grants) {
                return false;
            }
            if (row.buffered) slot.buffer.offer(row.buffered->payload, row.buffered->priority);
        }
        slots_ = std::move(next);
        return true;
    }

private:
    struct Slot {
        Timeline timeline;
        Tags grants = 0;
        PriorityBuffer<Intent> buffer;
    };

    static constexpr std::uint64_t bit(std::size_t i) noexcept { return std::uint64_t{1} << i; }

    std::array<Slot, N> slots_{};
    Config config_;
};
}
