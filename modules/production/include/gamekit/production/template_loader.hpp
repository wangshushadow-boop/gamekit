#pragma once

#include "recipe.hpp"
#include <filesystem>

namespace gamekit::production {
Recipe load_template(const std::filesystem::path& path);
}
