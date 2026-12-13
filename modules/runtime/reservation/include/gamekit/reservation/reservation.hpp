#pragma once

#include <cstdint>
#include <map>
#include <optional>

namespace gamekit::reservation {

using ResourceId = std::uint64_t;
using HolderId = std::uint64_t;
using Tick = std::uint64_t;

struct Token {
    ResourceId resource;
    HolderId holder;
    std::uint64_t serial;
    bool operator==(const Token&) const = default;
};

struct Reservation {
    std::uint64_t serial;
    Tick expires_at;
    bool operator==(const Reservation&) const = default;
};

struct PoolConfig {
    std::uint32_t capacity;
};

struct PoolSnapshot {
    ResourceId resource;
    std::uint32_t capacity;
    Tick now = 0;
    std::uint64_t last_serial = 0;
    std::map<HolderId, Reservation> active;
    bool operator==(const PoolSnapshot&) const = default;
};

class ReservationPool {
public:
    ReservationPool(ResourceId resource, std::uint32_t capacity);
    [[nodiscard]] PoolConfig config() const noexcept { return {state_.capacity}; }
    [[nodiscard]] bool validate_config(const PoolConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(PoolConfig config) noexcept;

    // 宿主先推进绝对时刻，再处理该刻度的请求。到期刻度不占名额。
    [[nodiscard]] bool advance(Tick now) noexcept;
    [[nodiscard]] std::uint32_t available() const noexcept;
    [[nodiscard]] std::optional<Token> acquire(HolderId holder, Tick duration);
    [[nodiscard]] bool valid(Token token) const noexcept;
    [[nodiscard]] bool release(Token token) noexcept;
    [[nodiscard]] PoolSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(PoolSnapshot snapshot);
private:
    PoolSnapshot state_;
};

} // namespace gamekit::reservation
