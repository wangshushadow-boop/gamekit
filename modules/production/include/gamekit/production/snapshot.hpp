#pragma once

#include "job.hpp"

namespace gamekit::production {
struct ProductionSnapshot {
    JobId last_id = 0;
    std::vector<ProductionJob> jobs;
    bool operator==(const ProductionSnapshot&) const = default;
};
}
