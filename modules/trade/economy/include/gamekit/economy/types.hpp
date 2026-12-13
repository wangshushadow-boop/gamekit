#pragma once

#include "types.h"
#include <cstdint>
#include <string_view>

namespace gamekit::economy {
using Error = economy_error;
using RequestId = std::uint64_t;
using WalletId = std::uint64_t;

template<class T> struct Result {
    Error error = ECONOMY_OK;
    T value{};
    explicit operator bool() const noexcept { return error == ECONOMY_OK; }
};

bool valid_identifier(std::string_view id) noexcept;
}
