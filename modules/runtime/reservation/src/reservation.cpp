#include "gamekit/reservation/reservation.hpp"
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace gamekit::reservation {

ReservationPool::ReservationPool(ResourceId resource, std::uint32_t capacity)
    : state_{resource, capacity, 0, 0, {}} {
    if (!resource || !validate_config({capacity})) throw std::invalid_argument("invalid reservation pool");
}

bool ReservationPool::validate_config(const PoolConfig& config) const noexcept {
    // 缩容不能撤销现有预约。
    return config.capacity > 0 && config.capacity >= state_.active.size();
}

bool ReservationPool::apply_config(PoolConfig config) noexcept {
    if (!validate_config(config)) return false;
    state_.capacity = config.capacity;
    return true;
}

bool ReservationPool::advance(Tick now) noexcept {
    if (now < state_.now) return false;
    std::erase_if(state_.active, [now](const auto& entry) { return entry.second.expires_at <= now; });
    state_.now = now;
    return true;
}

std::uint32_t ReservationPool::available() const noexcept {
    return state_.capacity - static_cast<std::uint32_t>(state_.active.size());
}

std::optional<Token> ReservationPool::acquire(HolderId holder, Tick duration) {
    if (!holder || !duration || !available() || duration > std::numeric_limits<Tick>::max() - state_.now ||
        state_.last_serial == std::numeric_limits<std::uint64_t>::max()) return std::nullopt;
    const Reservation entry{state_.last_serial + 1, state_.now + duration};
    if (!state_.active.try_emplace(holder, entry).second) return std::nullopt;
    state_.last_serial = entry.serial;
    return Token{state_.resource, holder, entry.serial};
}

bool ReservationPool::valid(Token token) const noexcept {
    const auto it = state_.active.find(token.holder);
    return token.resource == state_.resource && it != state_.active.end() && it->second.serial == token.serial;
}

bool ReservationPool::release(Token token) noexcept {
    if (!valid(token)) return false;
    state_.active.erase(token.holder);
    return true;
}

bool ReservationPool::restore(PoolSnapshot snapshot) {
    if (snapshot.resource != state_.resource || snapshot.capacity != state_.capacity ||
        snapshot.active.size() > snapshot.capacity) return false;
    std::set<std::uint64_t> serials;
    for (const auto& [holder, entry] : snapshot.active) {
        if (!holder || entry.expires_at <= snapshot.now || !entry.serial ||
            entry.serial > snapshot.last_serial || !serials.insert(entry.serial).second) return false;
    }
    // 回滚有效预约时保留已签发的最大序号，避免迟到的释放请求命中新预约。
    snapshot.last_serial = std::max(snapshot.last_serial, state_.last_serial);
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::reservation
