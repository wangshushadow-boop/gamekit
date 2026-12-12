#include "gamekit/spatial/spatial_api.h"
#include <stddef.h>

int main(void) {
    const spatial_target_query query = {SPATIAL_TARGET_CIRCLE, 0, 0, 0, 0, 1, 0};
    spatial_target_candidate candidates[2] = {{1,1,0}, {2,2,0}};
    uint32_t mask[2] = {9,9};
    if (spatial_query_targets(&query, candidates, 2, mask) != SPATIAL_OK || mask[0] != 1 || mask[1] != 0)
        return 1;
    if (spatial_query_targets(&query, NULL, 0, NULL) != SPATIAL_OK) return 1;
    candidates[1].id = 0;
    mask[0] = 9;
    if (spatial_query_targets(&query, candidates, 2, mask) != SPATIAL_INVALID_ARGUMENT || mask[0] != 9)
        return 1;
    return 0;
}
