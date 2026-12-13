#pragma once

#include <cstdint>

namespace gamekit::inventory {
using InventoryId = std::uint64_t;
using ItemId = std::uint64_t;
using ReservationId = std::uint64_t;

enum class InventoryError {
    none, invalid_argument, unknown_definition, duplicate_definition,
    invalid_inventory, invalid_item, insufficient_quantity, slots_full,
    weight_limit, incompatible_items, id_exhausted, not_empty, parse_error, io_error
};
template<class T> struct Result {
    InventoryError error = InventoryError::none;
    T value{};
    explicit operator bool() const noexcept { return error == InventoryError::none; }
};
}
