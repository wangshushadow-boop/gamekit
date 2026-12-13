#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace gamekit::vehicle {

using RiderId = std::uint64_t;

struct VehicleConfig {
    std::size_t seat_count{};
};

struct VehicleSnapshot {
    std::vector<RiderId> occupants;
    bool operator==(const VehicleSnapshot&) const = default;
};

class Vehicle {
public:
    static constexpr std::size_t driver_seat = 0;
    explicit Vehicle(std::size_t seat_count) : occupants_(seat_count) {}

    [[nodiscard]] VehicleConfig config() const noexcept { return {occupants_.size()}; }
    [[nodiscard]] bool validate_config(const VehicleConfig& next) const noexcept;
    [[nodiscard]] bool apply_config(VehicleConfig next);

    [[nodiscard]] RiderId occupant(std::size_t seat) const noexcept;
    [[nodiscard]] RiderId driver() const noexcept { return occupant(driver_seat); }
    [[nodiscard]] std::optional<std::size_t> seat_of(RiderId rider) const noexcept;

    [[nodiscard]] bool board(RiderId rider, std::size_t seat, bool can_drive = false) noexcept;
    [[nodiscard]] bool leave(RiderId rider) noexcept;
    [[nodiscard]] bool change_seat(RiderId rider, std::size_t seat, bool can_drive = false) noexcept;
    [[nodiscard]] bool handover(RiderId from, RiderId to, bool can_drive) noexcept;

    [[nodiscard]] VehicleSnapshot capture() const { return {occupants_}; }
    [[nodiscard]] bool restore(VehicleSnapshot snapshot);

private:
    [[nodiscard]] bool available(std::size_t seat, bool can_drive) const noexcept;
    std::vector<RiderId> occupants_;
};

} // namespace gamekit::vehicle
