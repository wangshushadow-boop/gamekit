#pragma once

#include <cstdint>

namespace gamekit::production {
using JobId = std::uint64_t;
using Milliseconds = std::uint64_t;
enum class JobState { queued, running, ready, claimed, cancelled };
enum class Error { none, invalid_argument, overflow, full, not_found, stale, not_ready, already_ready };

template<class T>
struct Result {
    Error error = Error::none;
    T value{};
    explicit operator bool() const noexcept { return error == Error::none; }
};
}
