#pragma once
#include "definition.hpp"
#include "slot.hpp"
#include "types.hpp"
#include <filesystem>
namespace gamekit::equipment {
Result<Layout> load_layout(const std::filesystem::path& path, std::string* diagnostic = nullptr);
Result<EquipmentDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
