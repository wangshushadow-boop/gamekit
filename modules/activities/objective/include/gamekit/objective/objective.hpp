#pragma once

#include <bit>
#include <cstdint>
#include <stdexcept>

namespace gamekit::objective {

// completed 只在本次更新首次满足目标时返回。
enum class Update { invalid, unchanged, advanced, completed };

struct CounterConfig {
    std::uint64_t target;
    bool operator==(const CounterConfig&) const = default;
};

struct DiscoveryConfig {
    std::uint64_t required;
    bool operator==(const DiscoveryConfig&) const = default;
};

class Counter {
public:
    struct Snapshot {
        std::uint64_t current, target;
        bool operator==(const Snapshot&) const = default;
    };

    explicit constexpr Counter(std::uint64_t target) : state_{0, target} {
        if (!target) throw std::invalid_argument("objective target must be positive");
    }

    constexpr std::uint64_t current() const noexcept { return state_.current; }
    constexpr std::uint64_t target() const noexcept { return state_.target; }
    constexpr bool complete() const noexcept { return current() == target(); }

    [[nodiscard]] constexpr CounterConfig config() const noexcept { return {target()}; }
    [[nodiscard]] constexpr bool validate_config(const CounterConfig& next) const noexcept {
        // 调参不得截断计数、绕过首次完成事件或重新打开已完成目标。
        return complete() ? next.target == target() : next.target > current();
    }
    [[nodiscard]] constexpr bool apply_config(CounterConfig next) noexcept {
        if (!validate_config(next)) return false;
        state_.target = next.target;
        return true;
    }

    constexpr Update add(std::uint64_t amount = 1) noexcept {
        if (!amount || complete()) return Update::unchanged;
        // 先比较差值，避免大额累加回绕。
        if (amount >= target() - current()) {
            state_.current = target();
            return Update::completed;
        }
        state_.current += amount;
        return Update::advanced;
    }

    constexpr Snapshot capture() const noexcept { return state_; }
    [[nodiscard]] constexpr bool restore(Snapshot saved) noexcept {
        if (saved.target != target() || saved.current > target()) return false;
        state_ = saved;
        return true;
    }

private:
    Snapshot state_;
};

class Discovery {
public:
    struct Snapshot {
        std::uint64_t found, required;
        bool operator==(const Snapshot&) const = default;
    };

    explicit constexpr Discovery(std::uint64_t required) : state_{0, required} {
        if (!required) throw std::invalid_argument("discovery set must not be empty");
    }

    constexpr std::uint64_t current() const noexcept { return std::popcount(state_.found); }
    constexpr std::uint64_t target() const noexcept { return std::popcount(state_.required); }
    constexpr bool complete() const noexcept { return state_.found == state_.required; }
    constexpr bool contains(std::uint64_t mask) const noexcept {
        return (state_.found & mask) == mask;
    }

    [[nodiscard]] constexpr DiscoveryConfig config() const noexcept { return {state_.required}; }
    [[nodiscard]] constexpr bool validate_config(const DiscoveryConfig& next) const noexcept {
        // 新集合必须包含全部已发现项，且保持完成状态不变。
        if (complete()) return next.required == state_.required;
        return (state_.found & ~next.required) == 0 && next.required != state_.found;
    }
    [[nodiscard]] constexpr bool apply_config(DiscoveryConfig next) noexcept {
        if (!validate_config(next)) return false;
        state_.required = next.required;
        return true;
    }

    constexpr Update discover(std::uint64_t flag) noexcept {
        if (!std::has_single_bit(flag) || !(state_.required & flag)) return Update::invalid;
        if (contains(flag)) return Update::unchanged;
        state_.found |= flag;
        return complete() ? Update::completed : Update::advanced;
    }

    constexpr Snapshot capture() const noexcept { return state_; }
    [[nodiscard]] constexpr bool restore(Snapshot saved) noexcept {
        if (saved.required != state_.required || (saved.found & ~state_.required)) return false;
        state_ = saved;
        return true;
    }

private:
    Snapshot state_;
};

} // namespace gamekit::objective
