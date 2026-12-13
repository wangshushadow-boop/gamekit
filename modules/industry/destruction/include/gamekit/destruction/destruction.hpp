#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::destruction {

using PartId = std::uint64_t;
using DamageSnapshot = std::map<PartId, std::int64_t>;

class DamageTracker {
public:
    [[nodiscard]] bool add(PartId id, std::int64_t durability);
    [[nodiscard]] std::optional<std::int64_t> durability(PartId id) const noexcept;

    // 每个编号只扣一次，成功返回本次首次失效的编号，失败整批不变。
    [[nodiscard]] std::optional<std::vector<PartId>> apply_damage(
        std::span<const PartId> affected, std::int64_t amount);

    [[nodiscard]] DamageSnapshot capture() const { return durability_; }
    [[nodiscard]] bool restore(DamageSnapshot snapshot);

private:
    DamageSnapshot durability_;
};

} // namespace gamekit::destruction
