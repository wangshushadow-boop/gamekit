#pragma once

#include "gamekit/action/types.hpp"

namespace gamekit::action {
struct Policy {
    Priority priority = 0;
    Tags required_tags = 0;
    Tags blocked_tags = 0;

    [[nodiscard]] constexpr bool permits(Tags tags) const noexcept {
        return (tags & required_tags) == required_tags && !(tags & blocked_tags);
    }

    // 优先级只用于缓存竞争，不能绕过标签或取消窗口。
    [[nodiscard]] constexpr Admission decide(Tags tags, Conflict conflict = Conflict::none,
                                             BufferMode buffer = BufferMode::never) const noexcept {
        if (!permits(tags))
            return buffer == BufferMode::when_blocked ? Admission::buffer : Admission::reject;
        if (conflict == Conflict::occupied)
            return buffer == BufferMode::never ? Admission::reject : Admission::buffer;
        return conflict == Conflict::interruptible ? Admission::interrupt : Admission::start;
    }
};
}
