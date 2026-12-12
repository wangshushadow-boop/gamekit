#include "gamekit/status_effect/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace gamekit::status_effect {
namespace {
void fields(const YAML::Node& node, std::unordered_set<std::string> required) {
    if (!node.IsMap()) throw std::runtime_error("状态效果配置必须是映射");
    for (const auto& row : node) {
        if (!row.first.IsScalar() || !required.erase(row.first.Scalar()))
            throw std::runtime_error("状态效果配置含未知字段或重复字段");
    }
    if (!required.empty()) throw std::runtime_error("状态效果配置缺少字段");
}

StackPolicy parse_policy(const std::string& value) {
    if (value == "independent") return StackPolicy::independent;
    if (value == "refresh") return StackPolicy::refresh;
    if (value == "replace") return StackPolicy::replace;
    if (value == "stack") return StackPolicy::stack;
    throw std::runtime_error("非法状态效果叠加策略");
}
}

EffectDefinition load_template(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("无法读取状态效果配置");
    const auto documents = YAML::LoadAll(input);
    if (documents.size() != 1) throw std::runtime_error("状态效果配置必须只有一个文档");
    const auto root = documents.front();
    fields(root, {"schema_version", "effect"});
    if (root["schema_version"].as<unsigned>() != 1) throw std::runtime_error("状态效果配置版本不匹配");
    const auto node = root["effect"];
    fields(node, {"id", "duration_s", "period_s", "tags", "policy", "max_stacks"});
    EffectDefinition d{
        node["id"].as<EffectId>(),
        node["duration_s"].as<double>(),
        node["period_s"].as<double>(),
        node["tags"].as<Tags>(),
        parse_policy(node["policy"].as<std::string>()),
        node["max_stacks"].as<std::uint32_t>()
    };
    if (!d.valid()) throw std::runtime_error("非法状态效果参数");
    return d;
}
}
