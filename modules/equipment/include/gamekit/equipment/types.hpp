#pragma once

#include <cstdint>

namespace gamekit::equipment {
using OwnerId = std::uint64_t;
using ItemId = std::uint64_t;

enum class EquipmentError : std::int32_t {
    none=0, invalid_argument=1, not_attached=4, already_attached=5,
    unknown_definition=6, duplicate_definition=7, invalid_item=8, incompatible_slot=9,
    slot_occupied=10, slot_empty=11, rejected=14, not_empty=15,
    parse_error=16, io_error=17, internal_error=18
};
template<class T> struct Result {
    EquipmentError error = EquipmentError::none;
    T value{};
    explicit operator bool() const noexcept { return error == EquipmentError::none; }
};
}
