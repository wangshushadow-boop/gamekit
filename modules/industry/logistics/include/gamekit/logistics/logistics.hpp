#pragma once

#include <cstdint>
#include <map>
#include <optional>

namespace gamekit::logistics {

using DeliveryId = std::uint64_t;
using LocationId = std::uint64_t;
using Tick = std::uint64_t;

struct Delivery {
    LocationId origin = 0;
    LocationId destination = 0;
    std::uint64_t load = 0;
    Tick arrival_tick = 0;
    bool operator==(const Delivery&) const = default;
};

struct ScheduleConfig {
    std::uint64_t capacity = 0;
};

struct ScheduleSnapshot {
    std::uint64_t capacity = 0;
    DeliveryId last_id = 0;
    std::map<DeliveryId, Delivery> active;
    bool operator==(const ScheduleSnapshot&) const = default;
};

class DeliverySchedule {
public:
    explicit DeliverySchedule(std::uint64_t capacity);
    [[nodiscard]] ScheduleConfig config() const noexcept { return {state_.capacity}; }
    [[nodiscard]] bool validate_config(const ScheduleConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(ScheduleConfig config) noexcept;
    [[nodiscard]] std::uint64_t available() const noexcept { return available_; }
    [[nodiscard]] std::optional<DeliveryId> schedule(Delivery delivery);
    [[nodiscard]] std::optional<Delivery> find(DeliveryId id) const noexcept;
    // 只有首次成功到达才会返回配送信息并释放运力。
    [[nodiscard]] std::optional<Delivery> arrive(DeliveryId id, Tick now) noexcept;
    [[nodiscard]] bool cancel(DeliveryId id) noexcept;
    [[nodiscard]] ScheduleSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(ScheduleSnapshot snapshot);

private:
    ScheduleSnapshot state_;
    std::uint64_t available_;
};

} // namespace gamekit::logistics
