#include "recast_world.hpp"
#include <new>
#include <stdexcept>
#include <utility>

namespace gamekit::navigation::recast {
Error RecastWorld::bind(const Mesh& mesh) {
    const auto* baked = dynamic_cast<const BakedMesh*>(&mesh);
    if (!baked) return Error::incompatible_mesh;

    try {
        auto candidate = std::make_unique<Workspace>();
        const auto status = candidate->query.init(&baked->nav, max_nodes_);
        if (const auto e = query_error(status); e != Error::none) return e;
        candidate->corridor.resize(max_nodes_);
        candidate->corners.resize(3 * (max_nodes_ + 2));
        workspace_ = std::move(candidate);
        return Error::none;
    } catch (const std::bad_alloc&) {
        return Error::out_of_memory;
    }
}
}

namespace gamekit::navigation {
std::unique_ptr<World> make_world(const WorldConfig& config) {
    // Detour 的节点池哈希表按节点上限的四分之一分配。
    if (config.max_nodes < 4 || config.max_nodes > 65535)
        throw std::invalid_argument("navigation max_nodes must be in [4, 65535]");
    return std::make_unique<recast::RecastWorld>(static_cast<int>(config.max_nodes));
}
}
