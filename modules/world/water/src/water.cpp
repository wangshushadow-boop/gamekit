#include "gamekit/water/water.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace gamekit::water {
namespace {

bool nonnegative(double value) {
    return std::isfinite(value) && value >= 0;
}

double level(const Region& region, double volume) {
    return region.elevation_m + volume / region.area_m2;
}

double capacity(const Region& region) {
    return (*region.spill_level_m - region.elevation_m) * region.area_m2;
}

bool valid(const WaterConfig& config, std::span<const double> volumes) {
    if (config.regions.size() != volumes.size()) return false;
    for (std::size_t i = 0; i < volumes.size(); ++i) {
        const auto& region = config.regions[i];
        if (!std::isfinite(region.elevation_m) || !std::isfinite(region.area_m2) || region.area_m2 <= 0 ||
            !nonnegative(volumes[i]) || !std::isfinite(level(region, volumes[i]))) return false;
        if (region.spill_level_m && (*region.spill_level_m < region.elevation_m ||
                                     !std::isfinite(capacity(region)))) return false;
    }

    // 边界双向通水，反向重复同样会导致重复结算。
    std::set<std::pair<std::size_t, std::size_t>> seen;
    for (const auto& edge : config.boundaries) {
        if (edge.from >= volumes.size() || edge.to >= volumes.size() || edge.from == edge.to ||
            !std::isfinite(edge.max_flow_m3_s) || edge.max_flow_m3_s <= 0 ||
            !seen.insert(std::minmax(edge.from, edge.to)).second) return false;
    }
    return true;
}

struct Transfer {
    std::size_t degree = 0;
    double incoming = 0;
    double outgoing = 0;
};

} // namespace

bool Water::restore(WaterSnapshot snapshot) {
    if (!valid(snapshot.config, snapshot.volumes_m3)) return false;
    state_ = std::move(snapshot);
    return true;
}

bool Water::validate_config(const WaterConfig& config) const {
    return valid(config, state_.volumes_m3);
}

bool Water::apply_config(WaterConfig config) {
    if (!validate_config(config)) return false;
    state_.config = std::move(config);
    return true;
}

std::optional<double> Water::volume_m3(std::size_t region) const noexcept {
    if (region >= state_.volumes_m3.size()) return std::nullopt;
    return state_.volumes_m3[region];
}

std::optional<double> Water::level_m(std::size_t region) const noexcept {
    if (region >= state_.volumes_m3.size()) return std::nullopt;
    return level(state_.config.regions[region], state_.volumes_m3[region]);
}

std::optional<StepResult> Water::step(double elapsed_s, std::span<const Exchange> exchanges) {
    const auto& [regions, boundaries] = state_.config;
    const auto count = regions.size();
    if (count == 0 || !std::isfinite(elapsed_s) || elapsed_s <= 0 ||
        (!exchanges.empty() && exchanges.size() != count)) return std::nullopt;

    StepResult result;
    result.regions.resize(count);
    result.flow_m3_s.resize(boundaries.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto rates = exchanges.empty() ? Exchange{} : exchanges[i];
        if (!nonnegative(rates.inflow_m3_s) || !nonnegative(rates.outflow_m3_s)) return std::nullopt;
        auto& next = result.regions[i];
        next.inflow_m3 = rates.inflow_m3_s * elapsed_s;
        const double available = state_.volumes_m3[i] + next.inflow_m3;
        const double request = rates.outflow_m3_s * elapsed_s;
        if (!std::isfinite(available) || !std::isfinite(request)) return std::nullopt;
        next.withdrawn_m3 = std::min(available, request);
        next.volume_m3 = available - next.withdrawn_m3;
        // 极端量级下，拒绝确认无法在水量中体现的入流或取水。
        if ((next.inflow_m3 > 0 && available == state_.volumes_m3[i]) ||
            (next.withdrawn_m3 > 0 && next.volume_m3 == available)) return std::nullopt;
        next.level_m = level(regions[i], next.volume_m3);
        if (!std::isfinite(next.level_m)) return std::nullopt;
    }

    // 所有边界用同一批水位计算，收到的水下步才能再次流出。
    std::vector<Transfer> transfers(count);
    for (const auto& edge : boundaries) {
        if (edge.blocked) continue;
        ++transfers[edge.from].degree;
        ++transfers[edge.to].degree;
    }
    for (std::size_t i = 0; i < boundaries.size(); ++i) {
        const auto& edge = boundaries[i];
        if (edge.blocked) continue;
        auto source = edge.from;
        auto target = edge.to;
        if (result.regions[source].level_m < result.regions[target].level_m) std::swap(source, target);
        const auto& high = result.regions[source];
        const double difference = high.level_m - result.regions[target].level_m;
        if (high.volume_m3 == 0 || difference == 0) continue;

        // 等水位所需体积为水位差乘以 A*B/(A+B)。按两端较大的连通数分摊，
        // 避免多条边同时抽空同一区域，或在汇流时越过上游最高水位。
        const auto [small, large] = std::minmax(regions[source].area_m2, regions[target].area_m2);
        const double equalize = difference * (small / (1 + small / large));
        const double limit = edge.max_flow_m3_s * elapsed_s;
        if (!std::isfinite(equalize) || !std::isfinite(limit)) return std::nullopt;
        auto& out = transfers[source];
        auto& in = transfers[target];
        const auto degree = static_cast<double>(std::max(out.degree, in.degree));
        const double share = std::min(high.volume_m3, equalize) / degree;
        const double moved = std::min({limit, share, high.volume_m3 - out.outgoing});
        if (moved <= 0 || high.volume_m3 - moved == high.volume_m3 ||
            result.regions[target].volume_m3 + moved == result.regions[target].volume_m3) continue;
        out.outgoing += moved;
        in.incoming += moved;
        result.flow_m3_s[i] = (source == edge.from ? moved : -moved) / elapsed_s;
    }

    for (std::size_t i = 0; i < count; ++i) {
        auto& next = result.regions[i];
        const auto& transfer = transfers[i];
        next.volume_m3 = next.volume_m3 - transfer.outgoing + transfer.incoming;
        if (!nonnegative(next.volume_m3)) return std::nullopt;
        if (regions[i].spill_level_m) {
            const double retained = std::min(next.volume_m3, capacity(regions[i]));
            next.overflow_m3 = next.volume_m3 - retained;
            next.volume_m3 = retained;
        }
        next.level_m = level(regions[i], next.volume_m3);
        if (!std::isfinite(next.level_m)) return std::nullopt;
        if (next.inflow_m3 > 0 || next.withdrawn_m3 > 0 || next.overflow_m3 > 0 ||
            transfer.incoming > 0 || transfer.outgoing > 0)
            result.affected.push_back(i);
    }
    // 所有区域结算完成后才写回，失败不留下半步水量。
    for (std::size_t i = 0; i < count; ++i) state_.volumes_m3[i] = result.regions[i].volume_m3;
    return result;
}

} // namespace gamekit::water
