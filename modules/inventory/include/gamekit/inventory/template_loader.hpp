#pragma once
#include "inventory_types.hpp"
#include <filesystem>
namespace gamekit::inventory {
Result<ItemDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
