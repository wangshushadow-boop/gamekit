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
        // 矛盾的标签要求永远无法满足，不能作为等待中的输入缓存。
        if ((required_tags & blocked_tags) ||
            (conflict != Conflict::none && conflict != Conflict::occupied && conflict != Conflict::interruptible) ||
            (buffer != BufferMode::never && buffer != BufferMode::on_conflict && buffer != BufferMode::when_blocked))
            return Admission::reject;
        if (!permits(tags))
            return buffer == BufferMode::when_blocked ? Admission::buffer : Admission::reject;
        if (conflict == Conflict::occupied)
            return buffer == BufferMode::never ? Admission::reject : Admission::buffer;
        return conflict == Conflict::interruptible ? Admission::interrupt : Admission::start;
    }
};
}
