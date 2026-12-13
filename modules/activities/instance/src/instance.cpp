#include "gamekit/instance/instance.hpp"
#include <limits>
#include <stdexcept>

namespace gamekit::instance {

Challenge::Challenge(InstanceId instance, std::uint32_t stages)
    : state_{{instance, 1}, stages} {
    if (!instance || !stages) throw std::invalid_argument("invalid challenge instance or stage count");
}

bool Challenge::validate_config(const ChallengeConfig& config) const noexcept {
    // 只有推进关卡才能触发完成，已通关的挑战需先重置才能改关数。
    return completed() ? config.stages == state_.stages : config.stages > cleared();
}

bool Challenge::apply_config(ChallengeConfig config) noexcept {
    if (!validate_config(config)) return false;
    state_.stages = config.stages;
    return true;
}

bool Challenge::admit(RunId id, PartyId party, bool eligible) noexcept {
    if (id != run() || !eligible || !party || (state_.party && state_.party != party)) return false;
    state_.party = party;
    return true;
}

AdvanceResult Challenge::advance(RunId id, PartyId party, std::uint32_t stage) noexcept {
    // 先判定完成，避免最后一关编号加一回绕。
    if (id != run() || !party || state_.party != party || completed() || stage != cleared() + 1)
        return AdvanceResult::rejected;
    state_.cleared = stage;
    return completed() ? AdvanceResult::completed : AdvanceResult::progressed;
}

bool Challenge::reset(RunId id) noexcept {
    if (id != run() || id.generation == std::numeric_limits<std::uint64_t>::max()) return false;
    state_ = {{id.instance, id.generation + 1}, state_.stages};
    return true;
}

bool Challenge::restore(ChallengeSnapshot snapshot) noexcept {
    if (snapshot.run.instance != run().instance || snapshot.stages != state_.stages ||
        snapshot.cleared > snapshot.stages || (!snapshot.party && snapshot.cleared)) return false;
    // 旧存档不能重新启用旧代次，也不能让同一次挑战再次触发完成。
    if (snapshot.run.generation < run().generation) return false;
    if (snapshot.run == run() && ((party() && party() != snapshot.party) || cleared() > snapshot.cleared))
        return false;
    state_ = snapshot;
    return true;
}

} // namespace gamekit::instance
