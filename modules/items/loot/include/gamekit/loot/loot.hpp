#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::loot {

using ItemId = std::uint64_t;
using Drops = std::map<ItemId, std::uint32_t>;

struct Item {
    ItemId id;
    std::uint32_t min_count = 1;
    std::uint32_t max_count = 1;
};

struct ChanceEntry {
    Item item;
    double probability;
};

struct WeightedEntry {
    Item item;
    std::uint32_t weight;
};

struct Table {
    std::vector<Item> guaranteed;
    std::vector<ChanceEntry> independent;
    std::vector<std::vector<WeightedEntry>> groups;
};

// 每轮按表内顺序取 [0, 1) 样本。失败返回 nullopt，成功时可无产出。
[[nodiscard]] std::optional<Drops> roll(const Table& table, std::span<const double> samples = {},
                                        std::uint32_t rounds = 1);

} // namespace gamekit::loot
