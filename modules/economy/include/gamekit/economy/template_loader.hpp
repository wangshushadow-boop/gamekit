#pragma once
#include "economy_types.hpp"
#include <filesystem>
namespace gamekit::economy {Result<MarketDefinition> load_template(const std::filesystem::path&,std::string* diagnostic=nullptr);}
