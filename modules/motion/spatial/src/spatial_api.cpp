#include "gamekit/spatial/target_query.hpp"
#include <cstddef>

static_assert(sizeof(spatial_target_query) == 28 && offsetof(spatial_target_query, half_angle_deg) == 24);
static_assert(sizeof(spatial_target_candidate) == 16 && offsetof(spatial_target_candidate, x) == 8);

extern "C" spatial_error spatial_query_targets(const spatial_target_query* query,
                                              const spatial_target_candidate* candidates,
                                              uint32_t count, uint32_t* out_mask) {
    if (!query || (count && (!candidates || !out_mask))) return SPATIAL_INVALID_ARGUMENT;
    if (!count) return gamekit::spatial::query_targets(*query, {}, {});
    return gamekit::spatial::query_targets(*query, {candidates, count}, {out_mask, count});
}
