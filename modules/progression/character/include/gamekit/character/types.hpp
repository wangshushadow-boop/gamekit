#pragma once
#include <cstdint>

namespace gamekit::character {
// 宿主分配非零编号，同一管理器内唯一。
using CharacterId=std::uint64_t;

enum class CharacterError {
    none, invalid_id, unknown_template, invalid_argument, duplicate_template,
    duplicate_id, invalid_state, parse_error, io_error
};

template<class T> struct Result {
    CharacterError error=CharacterError::none;
    T value{};
    explicit operator bool() const noexcept {return error==CharacterError::none;}
};
}
