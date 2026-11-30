#pragma once
#include "equipment_types.hpp"
#include <filesystem>
namespace gamekit::equipment {
Result<EquipmentDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
