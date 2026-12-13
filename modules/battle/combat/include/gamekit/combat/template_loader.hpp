#pragma once

#include "combat_yaml_api.h"
#include "types.hpp"
#include <filesystem>
#include <string>

namespace YAML { class Node; }

namespace gamekit::combat {
struct CombatDefinition {
    std::uint32_t schema_version = 1;
    std::string id;
    Rule rule{};
};

struct TemplateResult {
    Error error = COMBAT_OK;
    CombatDefinition value{};
    explicit operator bool() const noexcept { return error == COMBAT_OK; }
};

[[nodiscard]] TemplateResult parse_template(const YAML::Node& root, std::string* diagnostic = nullptr);
[[nodiscard]] TemplateResult load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
