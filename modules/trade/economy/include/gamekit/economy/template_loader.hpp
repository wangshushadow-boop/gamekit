#pragma once

#include "market.hpp"
#include <filesystem>

namespace gamekit::economy {
Result<MarketDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
