#include "gamekit/logistics/logistics.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace gamekit::logistics {
namespace {

bool fits(const Delivery& delivery, std::uint64_t available) noexcept {
    return delivery.origin && delivery.destination && delivery.origin != delivery.destination
        && delivery.load && delivery.load <= available;
}

} // namespace

DeliverySchedule::DeliverySchedule(std::uint64_t capacity)
    : state_{capacity, 0, {}}, available_(capacity) {
    if (!capacity) throw std::invalid_argument("Delivery capacity must be positive");
}

bool DeliverySchedule::validate_config(const ScheduleConfig& config) const noexcept {
    return config.capacity > 0 && config.capacity >= state_.capacity - available_;
}

bool DeliverySchedule::apply_config(ScheduleConfig config) noexcept {
    if (!validate_config(config)) return false;
    // 在途载荷不变，按新总运力重算可用额度。
    const auto in_transit = state_.capacity - available_;
    state_.capacity = config.capacity;
    available_ = config.capacity - in_transit;
    return true;
}

std::optional<DeliveryId> DeliverySchedule::schedule(Delivery delivery) {
    if (!fits(delivery, available_) || state_.last_id == std::numeric_limits<DeliveryId>::max())
        return std::nullopt;
    const auto id = state_.last_id + 1;
    state_.active.emplace(id, delivery);
    state_.last_id = id;
    available_ -= delivery.load;
    return id;
}

std::optional<Delivery> DeliverySchedule::find(DeliveryId id) const noexcept {
    const auto it = state_.active.find(id);
    if (it == state_.active.end()) return std::nullopt;
    return it->second;
}

std::optional<Delivery> DeliverySchedule::arrive(DeliveryId id, Tick now) noexcept {
    const auto it = state_.active.find(id);
    if (it == state_.active.end() || now < it->second.arrival_tick) return std::nullopt;
    const auto delivery = it->second;
    available_ += delivery.load;
    state_.active.erase(it);
    return delivery;
}

bool DeliverySchedule::cancel(DeliveryId id) noexcept {
    const auto it = state_.active.find(id);
    if (it == state_.active.end()) return false;
    available_ += it->second.load;
    state_.active.erase(it);
    return true;
}

bool DeliverySchedule::restore(ScheduleSnapshot snapshot) {
    if (snapshot.capacity != state_.capacity) return false;
    // 逐笔扣减可用运力，避免累计载荷溢出后通过校验。
    auto remaining = snapshot.capacity;
    for (const auto& [id, delivery] : snapshot.active) {
        if (!id || id > snapshot.last_id || !fits(delivery, remaining)) return false;
        remaining -= delivery.load;
    }
    // 回滚后不复用已签发编号，防止旧到达通知误领新任务。
    snapshot.last_id = std::max(snapshot.last_id, state_.last_id);
    state_ = std::move(snapshot);
    available_ = remaining;
    return true;
}

} // namespace gamekit::logistics
