#pragma once

#include "gamekit/action/types.hpp"
#include <optional>
#include <utility>

namespace gamekit::action {
template<class Intent>
class PriorityBuffer {
public:
    struct Entry {
        Intent payload;
        Priority priority;
    };

    [[nodiscard]] const Entry* peek() const noexcept {
        return entry_ ? &*entry_ : nullptr;
    }

    // 同优先级保留首次输入。
    bool offer(Intent intent, Priority priority) {
        if (entry_ && entry_->priority >= priority) return false;
        entry_ = Entry{std::move(intent), priority};
        return true;
    }

    std::optional<Intent> take() {
        if (!entry_) return std::nullopt;
        auto intent = std::move(entry_->payload);
        clear();
        return intent;
    }

    void clear() noexcept { entry_.reset(); }

private:
    std::optional<Entry> entry_;
};
}
