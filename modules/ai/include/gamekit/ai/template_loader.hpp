#pragma once
#include "ai_types.hpp"
#include <filesystem>
namespace gamekit::ai {Result<Definition> load_template(const std::filesystem::path&,std::string* diagnostic=nullptr);}
