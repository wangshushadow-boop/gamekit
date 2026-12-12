#include "gamekit/ability/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace gamekit::ability {
namespace {
void fields(const YAML::Node& node, std::unordered_set<std::string> required) {
    if (!node.IsMap()) throw std::runtime_error("能力配置必须是映射");
    for (const auto& row : node) {
        if (!row.first.IsScalar() || !required.erase(row.first.Scalar()))
            throw std::runtime_error("能力配置含未知字段或重复字段");
    }
    if (!required.empty()) throw std::runtime_error("能力配置缺少字段");
}
}

AbilityDefinition load_template(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("无法读取能力配置");
    const auto documents = YAML::LoadAll(input);
    if (documents.size() != 1) throw std::runtime_error("能力配置必须只有一个文档");
    const auto root = documents.front();
    fields(root, {"schema_version", "ability"});
    if (root["schema_version"].as<unsigned>() != 1) throw std::runtime_error("能力配置版本不匹配");
    const auto node = root["ability"];
    fields(node, {"id", "costs", "required_tags", "blocked_tags", "cooldown_s",
        "cooldown_group", "shared_cooldown_s", "max_charges", "recharge_s"});
    AbilityDefinition d;
    if (!node["id"].IsScalar()) throw std::runtime_error("能力编号必须为标量");
    d.id = node["id"].as<std::string>();
    d.required_tags = node["required_tags"].as<Tags>();
    d.blocked_tags = node["blocked_tags"].as<Tags>();
    d.cooldown_s = node["cooldown_s"].as<double>();
    d.cooldown_group = node["cooldown_group"].as<GroupId>();
    d.shared_cooldown_s = node["shared_cooldown_s"].as<double>();
    d.max_charges = node["max_charges"].as<std::uint32_t>();
    d.recharge_s = node["recharge_s"].as<double>();
    if (!node["costs"].IsSequence()) throw std::runtime_error("能力消耗必须为列表");
    for (const auto& cost : node["costs"]) {
        fields(cost, {"resource", "amount"});
        if (!cost["resource"].IsScalar()) throw std::runtime_error("资源名必须为标量");
        d.costs.push_back({cost["resource"].as<std::string>(), cost["amount"].as<double>()});
    }
    if (!d.valid()) throw std::runtime_error("非法能力参数");
    return d;
}
}
