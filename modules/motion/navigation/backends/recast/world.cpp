#include "recast_world.hpp"
#include <new>
#include <stdexcept>
#include <utility>

namespace gamekit::navigation::recast {
Error RecastWorld::validate_config(const WorldConfig& config) const {
    // Detour 的节点池哈希表按节点上限的四分之一分配。
    return config.max_nodes >= 4 && config.max_nodes <= 65535 ? Error::none : Error::invalid_argument;
}

Error RecastWorld::bind(const Mesh& mesh, const WorldConfig& config) {
    const auto* baked = dynamic_cast<const BakedMesh*>(&mesh);
    if (!baked) return Error::incompatible_mesh;

    try {
        auto candidate = std::make_unique<Workspace>();
        const auto status = candidate->query.init(&baked->nav, static_cast<int>(config.max_nodes));
        if (const auto e = query_error(status); e != Error::none) return e;
        candidate->corridor.resize(config.max_nodes);
        candidate->corners.resize(3 * (config.max_nodes + 2));
        workspace_ = std::move(candidate);
        return Error::none;
    } catch (const std::bad_alloc&) {
        return Error::out_of_memory;
    }
}
}

namespace gamekit::navigation {
std::unique_ptr<World> make_world(const WorldConfig& config) {
    auto world = std::make_unique<recast::RecastWorld>();
    if (world->apply_config(config) != Error::none)
        throw std::invalid_argument("navigation max_nodes must be in [4, 65535]");
    return world;
}
}
