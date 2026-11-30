#pragma once
#include "combat_types.hpp"
#include <filesystem>
namespace gamekit::combat {
Result<CombatDefinition> load_template(const std::filesystem::path& path,std::string* diagnostic=nullptr);
}
