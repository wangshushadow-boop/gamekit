#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::energy {

using Amount = std::int64_t;

struct Storage {
    Amount stored = 0;
    Amount capacity = 0;
};

struct Allocation {
    std::vector<Amount> supplied; // 与需求列表一一对应
    Amount stored = 0;           // 期末储能
    Amount curtailed = 0;        // 充满后的弃电
};

// 按输入顺序分配单步能量。负数或初始储能超过容量时返回空值。
[[nodiscard]] std::optional<Allocation> allocate(Amount generated, Storage storage,
                                                 std::span<const Amount> demands);

} // namespace gamekit::energy
