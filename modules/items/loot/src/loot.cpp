#include "gamekit/loot/loot.hpp"
#include <algorithm>
#include <limits>

namespace gamekit::loot {
namespace {

bool valid(Item item) {
    return item.id && item.min_count && item.min_count <= item.max_count;
}

} // namespace

std::optional<Drops> roll(const Table& table, std::span<const double> samples, std::uint32_t rounds) {
    if (!rounds || (table.guaranteed.empty() && table.independent.empty() && table.groups.empty()))
        return std::nullopt;

    // 先校验所有条目，避免坏配置只在特定样本下暴露。
    if (!std::all_of(table.guaranteed.begin(), table.guaranteed.end(), valid)) return std::nullopt;
    for (const auto& entry : table.independent) {
        if (!valid(entry.item) || !(entry.probability >= 0 && entry.probability <= 1))
            return std::nullopt;
    }
    std::vector<std::uint64_t> totals;
    totals.reserve(table.groups.size());
    for (const auto& group : table.groups) {
        if (group.empty()) return std::nullopt;
        std::uint64_t sum = 0;
        for (const auto& entry : group) {
            if (!valid(entry.item) || !entry.weight) return std::nullopt;
            sum += entry.weight;
            if (sum > (std::uint64_t{1} << 53)) return std::nullopt;
        }
        totals.push_back(sum);
    }

    auto next = [&]() -> std::optional<double> {
        if (samples.empty()) return std::nullopt;
        const double value = samples.front();
        if (!(value >= 0 && value < 1)) return std::nullopt;
        samples = samples.subspan(1);
        return value;
    };
    Drops drops;
    auto add = [&](Item item, std::uint32_t times = 1) {
        auto count = item.min_count;
        if (count != item.max_count) {
            const auto sample = next();
            if (!sample) return false;
            count += static_cast<std::uint32_t>(*sample * (item.max_count - item.min_count + 1));
        }
        auto& total = drops[item.id];
        const auto amount = static_cast<std::uint64_t>(count) * times;
        if (amount > std::numeric_limits<std::uint32_t>::max() - total) return false;
        total += static_cast<std::uint32_t>(amount);
        return true;
    };

    // 固定保底不取样，可一次结算所有轮，避免大轮数的空转。
    bool variable = false;
    for (const auto& item : table.guaranteed) {
        if (item.min_count != item.max_count) variable = true;
        else if (!add(item, rounds)) return std::nullopt;
    }
    if (!variable && table.independent.empty() && table.groups.empty()) return drops;
    for (std::uint32_t round = 0; round < rounds; ++round) {
        for (const auto& item : table.guaranteed) {
            if (item.min_count != item.max_count && !add(item)) return std::nullopt;
        }
        for (const auto& entry : table.independent) {
            const auto sample = next();
            if (!sample || (*sample < entry.probability && !add(entry.item))) return std::nullopt;
        }
        for (std::size_t i = 0; i < table.groups.size(); ++i) {
            const auto sample = next();
            if (!sample) return std::nullopt;
            std::uint64_t end = 0;
            for (const auto& entry : table.groups[i]) {
                end += entry.weight;
                if (*sample < static_cast<double>(end) / static_cast<double>(totals[i])) {
                    if (!add(entry.item)) return std::nullopt;
                    break;
                }
            }
        }
    }
    return drops;
}

} // namespace gamekit::loot
