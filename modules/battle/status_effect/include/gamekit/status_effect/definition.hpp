#pragma once

#include "types.hpp"
#include <cmath>

namespace gamekit::status_effect {
struct EffectDefinition {
    EffectId id = 0;
    double duration_s = 0; // 0 表示永久
    double period_s = 0;   // 0 表示无周期触发
    Tags tags = 0;
    StackPolicy policy = StackPolicy::refresh;
    std::uint32_t max_stacks = 1;

    bool operator==(const EffectDefinition&) const = default;

    bool valid() const noexcept {
        if (!id || !std::isfinite(duration_s) || duration_s < 0 ||
            !std::isfinite(period_s) || period_s < 0) return false;
        switch (policy) {
        case StackPolicy::independent:
        case StackPolicy::refresh:
        case StackPolicy::replace: return max_stacks == 1;
        case StackPolicy::stack: return max_stacks > 1;
        }
        return false;
    }
};

// 存活的同编号效果共享这些规则。持续时间由每次施加单独指定。
struct EffectConfig {
    EffectId id = 0;
    double period_s = 0;
    Tags tags = 0;
    StackPolicy policy = StackPolicy::refresh;
    std::uint32_t max_stacks = 1;

    bool operator==(const EffectConfig&) const = default;

    [[nodiscard]] EffectDefinition definition(double duration_s) const noexcept {
        return {id, duration_s, period_s, tags, policy, max_stacks};
    }
};
}
