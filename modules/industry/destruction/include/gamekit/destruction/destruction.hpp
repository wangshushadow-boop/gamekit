#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::destruction {

using PartId = std::uint64_t;

struct PartDurability {
    std::int64_t maximum = 0;
    std::int64_t remaining = 0;
    bool operator==(const PartDurability&) const = default;
};

using DamageSnapshot = std::map<PartId, PartDurability>;

struct DamageBatch {
    std::span<const PartId> affected;
    std::int64_t amount = 0;
};

// 宿主串行调用。编号在实例内唯一，构件失效后仍占用编号。查询返回值副本。
class DamageTracker {
public:
    [[nodiscard]] bool add(PartId id, std::int64_t durability);
    [[nodiscard]] std::optional<std::int64_t> durability(PartId id) const noexcept;
    // 返回实际恢复的点数。已满返回 0，失效、未知或点数非正返回空。
    [[nodiscard]] std::optional<std::int64_t> repair(PartId id, std::int64_t amount) noexcept;

    // 仅在调用期间借用各批输入。同批去重，跨批累扣，任一批无效则全部不变。
    // 首次失效清单按批次顺序返回，同批按编号升序。
    [[nodiscard]] std::optional<std::vector<PartId>> apply_damage(
        std::span<const DamageBatch> batches);

    [[nodiscard]] DamageSnapshot capture() const { return durability_; }
    [[nodiscard]] bool restore(DamageSnapshot snapshot);

private:
    DamageSnapshot durability_;
};

} // namespace gamekit::destruction
