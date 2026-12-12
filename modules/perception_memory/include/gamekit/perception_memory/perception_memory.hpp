#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

namespace gamekit::perception_memory {

using TargetId = std::uint64_t;
using Tick = std::uint64_t;

// 每个观察者保存一条线索，位置、朝向等数据由宿主按值提供。
template<class Clue>
class Memory {
public:
    TargetId target() const noexcept { return target_; }
    const Clue& clue() const noexcept { return clue_; }
    Tick observed_at() const noexcept { return observed_; }
    std::optional<Tick> lost_since() const noexcept { return lost_; }

    bool observe(TargetId target, const Clue& clue, Tick now) {
        if (!target || now < observed_ || (lost_ && now < *lost_)) return false;
        clue_ = clue;
        target_ = target;
        observed_ = now;
        lost_.reset();
        return true;
    }

    bool lose(Tick now) noexcept {
        if (!target_ || lost_ || now < observed_) return false;
        lost_ = now;
        return true;
    }

    [[nodiscard]] bool can_receive(const Memory& source, Tick now) const noexcept {
        return lost_ && *lost_ <= now && !source.lost_ && target_ == source.target_
            && observed_ < source.observed_ && source.observed_ <= now;
    }

    bool receive(const Memory& source, Tick now, bool replace_clue = true) {
        if (!can_receive(source, now)) return false;
        // 收到同伴的目击不会恢复自身视线，也不重置丢失时间。
        if (replace_clue) clue_ = source.clue_;
        observed_ = source.observed_;
        return true;
    }

    bool forget_if_expired(Tick now, double timeout_s, double tick_s) {
        if (!lost_ || now < *lost_ || now < observed_ || !std::isfinite(timeout_s)
            || timeout_s < 0 || !std::isfinite(tick_s) || tick_s <= 0) return false;
        if (static_cast<double>(now - *lost_) * tick_s < timeout_s) return false;
        *this = {};
        return true;
    }

private:
    TargetId target_ = 0;
    Clue clue_{};
    Tick observed_ = 0;
    std::optional<Tick> lost_;
};

} // namespace gamekit::perception_memory
