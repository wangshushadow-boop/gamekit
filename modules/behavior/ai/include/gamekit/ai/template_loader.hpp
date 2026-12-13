#pragma once

#include "ai_yaml_api.h"
#include "schedule.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace YAML { class Node; }

namespace gamekit::ai {
struct Definition {
    std::uint32_t schema_version = 2;
    std::string id;
    Rule rule{};
    std::vector<Behavior> behaviors;
    ScheduleConfig schedule;
};

struct TemplateResult {
    Error error = AI_OK;
    Definition value{};
    explicit operator bool() const noexcept { return error == AI_OK; }
};

[[nodiscard]] TemplateResult parse_template(const YAML::Node& root, std::string* diagnostic = nullptr);
[[nodiscard]] TemplateResult load_template(const std::filesystem::path& path, std::string* diagnostic = nullptr);
}
