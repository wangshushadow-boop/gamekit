#include "gamekit/energy/energy.hpp"
#include <algorithm>

namespace gamekit::energy {

std::optional<Allocation> allocate(Amount generated, Storage storage,
                                   std::span<const Amount> demands) {
    if (generated < 0 || storage.stored < 0 || storage.stored > storage.capacity)
        return std::nullopt;

    Allocation result;
    result.supplied.reserve(demands.size());
    for (const Amount demand : demands) {
        if (demand < 0) return std::nullopt;
        // 两项之和受当前需求限制，无须先累加发电量和储能。
        const Amount direct = std::min(demand, generated);
        const Amount discharge = std::min(demand - direct, storage.stored);
        generated -= direct;
        storage.stored -= discharge;
        result.supplied.push_back(direct + discharge);
    }

    const Amount charge = std::min(generated, storage.capacity - storage.stored);
    result.stored = storage.stored + charge;
    result.curtailed = generated - charge;
    return result;
}

} // namespace gamekit::energy
