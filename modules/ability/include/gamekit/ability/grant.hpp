#pragma once

#include "definition.hpp"

namespace gamekit::ability {
struct AbilityGrant {
    AbilityDefinition definition;
    SourceId source = 0;
};
}
