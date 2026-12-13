#include "gamekit/vehicle/vehicle.hpp"
#include <unordered_set>
#include <utility>

namespace gamekit::vehicle {

bool Vehicle::validate_config(const VehicleConfig& next) const noexcept {
    if (next.seat_count > occupants_.max_size()) return false;
    // 只允许裁去连续空尾座，乘员换座或下车由宿主显式安排。
    for (auto seat = next.seat_count; seat < occupants_.size(); ++seat)
        if (occupants_[seat]) return false;
    return true;
}

bool Vehicle::apply_config(VehicleConfig next) {
    if (!validate_config(next)) return false;
    occupants_.resize(next.seat_count);
    return true;
}

RiderId Vehicle::occupant(std::size_t seat) const noexcept {
    return seat < occupants_.size() ? occupants_[seat] : 0;
}

std::optional<std::size_t> Vehicle::seat_of(RiderId rider) const noexcept {
    if (!rider) return std::nullopt;
    for (std::size_t seat = 0; seat < occupants_.size(); ++seat)
        if (occupants_[seat] == rider) return seat;
    return std::nullopt;
}

bool Vehicle::available(std::size_t seat, bool can_drive) const noexcept {
    return seat < occupants_.size() && !occupants_[seat] && (seat != driver_seat || can_drive);
}

bool Vehicle::board(RiderId rider, std::size_t seat, bool can_drive) noexcept {
    if (!rider || !available(seat, can_drive) || seat_of(rider)) return false;
    occupants_[seat] = rider;
    return true;
}

bool Vehicle::leave(RiderId rider) noexcept {
    const auto seat = seat_of(rider);
    if (!seat) return false;
    occupants_[*seat] = 0;
    return true;
}

bool Vehicle::change_seat(RiderId rider, std::size_t seat, bool can_drive) noexcept {
    const auto current = seat_of(rider);
    if (!current || !available(seat, can_drive)) return false;
    // 目标座位和许可都通过校验后才释放原座位。
    std::swap(occupants_[*current], occupants_[seat]);
    return true;
}

bool Vehicle::handover(RiderId from, RiderId to, bool can_drive) noexcept {
    if (!can_drive || !from || from != driver() || from == to) return false;
    const auto passenger = seat_of(to);
    if (!passenger) return false;
    std::swap(occupants_[driver_seat], occupants_[*passenger]);
    return true;
}

bool Vehicle::restore(VehicleSnapshot snapshot) {
    if (snapshot.occupants.size() != occupants_.size()) return false;
    std::unordered_set<RiderId> riders;
    for (const auto rider : snapshot.occupants)
        if (rider && !riders.insert(rider).second) return false;
    occupants_ = std::move(snapshot.occupants);
    return true;
}

} // namespace gamekit::vehicle
