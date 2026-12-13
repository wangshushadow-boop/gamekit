#pragma once

#include "definition.hpp"
#include <filesystem>

namespace gamekit::ability {
AbilityDefinition load_template(const std::filesystem::path& path);
}
