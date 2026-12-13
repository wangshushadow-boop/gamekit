#include "gamekit/ai/template_loader.hpp"
#include "gamekit/ai/rule.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace gamekit::ai {
namespace {
// 拒绝未知字段、重复键；缺失必填字段由读取操作报错。
void check_keys(const YAML::Node& node, std::initializer_list<std::string_view> allowed) {
    if (!node.IsMap()) throw std::runtime_error("配置节点必须是映射");
    std::unordered_set<std::string> seen;
    for (const auto& entry : node) {
        if (!entry.first.IsScalar()) throw std::runtime_error("字段名必须是字符串");
        const auto key = entry.first.Scalar();
        bool known = false;
        for (auto name : allowed) if (name == key) known = true;
        if (!known || !seen.insert(key).second)
            throw std::runtime_error("未知或重复字段: " + key);
    }
}

// yaml-cpp 的 as<string>() 会转换部分非字符串标量，因此先校验。
std::string read_text(const YAML::Node& node) {
    if (!node.IsScalar()) throw std::runtime_error("字段必须是字符串");
    const auto tag = node.Tag();
    if (tag == "!" || tag == "tag:yaml.org,2002:str") return node.Scalar();
    if (tag != "?") throw std::runtime_error("字段类型不是字符串");
    bool numeric = true, boolean = true;
    try { (void)node.as<double>(); } catch (const YAML::Exception&) { numeric = false; }
    try { (void)node.as<bool>(); } catch (const YAML::Exception&) { boolean = false; }
    if (numeric || boolean) throw std::runtime_error("数字或布尔形式的字符串必须加引号");
    return node.Scalar();
}
template<class T> T read_number(const YAML::Node& node) {
    if (!node.IsScalar()) throw std::runtime_error("字段必须是数值");
    const auto tag = node.Tag();
    if (tag != "?" && tag != "tag:yaml.org,2002:int" && tag != "tag:yaml.org,2002:float")
        throw std::runtime_error("字段类型不是数值");
    return node.as<T>();
}

std::uint32_t read_flags(const YAML::Node& node) {
    const auto value = read_number<double>(node);
    if (!std::isfinite(value) || value < 0 || value > UINT32_MAX || std::floor(value) != value)
        throw std::runtime_error("无效标记");
    return static_cast<std::uint32_t>(value);
}

std::uint32_t targeting_mode(const YAML::Node& node) {
    const auto mode = read_text(node);
    if (mode == "weighted") return AI_WEIGHTED;
    if (mode == "nearest") return AI_NEAREST;
    if (mode == "highest_threat") return AI_HIGHEST_THREAT;
    throw std::runtime_error("未知目标选择策略");
}

std::uint32_t target_condition(const YAML::Node& node) {
    const auto condition = read_text(node);
    if (condition == "any") return AI_TARGET_ANY;
    if (condition == "none") return AI_TARGET_NONE;
    if (condition == "present") return AI_TARGET_PRESENT;
    if (condition == "near") return AI_TARGET_NEAR;
    if (condition == "far") return AI_TARGET_FAR;
    throw std::runtime_error("未知行为目标条件");
}

Rule read_rule(const YAML::Node& node) {
    check_keys(node, {"radius_m", "half_angle_deg", "distance_weight", "threat_weight",
                      "priority_weight", "required_flags", "excluded_flags", "targeting"});
    const Rule rule{
        read_number<float>(node["radius_m"]), read_number<float>(node["half_angle_deg"]),
        read_number<float>(node["distance_weight"]), read_number<float>(node["threat_weight"]),
        read_number<float>(node["priority_weight"]), read_flags(node["required_flags"]),
        read_flags(node["excluded_flags"]), targeting_mode(node["targeting"])
    };
    if (!valid_rule(rule)) throw std::runtime_error("无效 AI 规则");
    return rule;
}

Behavior read_behavior(const YAML::Node& node) {
    check_keys(node, {"action", "required_flags", "excluded_flags", "target", "score"});
    const Behavior behavior{
        read_number<std::uint32_t>(node["action"]), read_number<std::uint32_t>(node["required_flags"]),
        read_number<std::uint32_t>(node["excluded_flags"]), target_condition(node["target"]),
        read_number<float>(node["score"])
    };
    if (!valid_behavior(behavior)) throw std::runtime_error("行为编号、条件或评分无效");
    return behavior;
}

ScheduleConfig read_schedule(const YAML::Node& node) {
    check_keys(node, {"period_ticks", "windows"});
    ScheduleConfig config;
    config.period_ticks = read_number<std::uint64_t>(node["period_ticks"]);
    const auto rows = node["windows"];
    if (!rows.IsSequence() || rows.size() > UINT32_MAX) throw std::runtime_error("时段表格式无效");
    config.windows.reserve(rows.size());
    for (const auto& row : rows) {
        check_keys(row, {"start_tick", "end_tick", "action", "score"});
        config.windows.push_back({
            read_number<std::uint64_t>(row["start_tick"]), read_number<std::uint64_t>(row["end_tick"]),
            read_number<std::uint32_t>(row["action"]), read_number<float>(row["score"])
        });
    }
    if (!Schedule::validate_config(config)) throw std::runtime_error("时段周期、窗口或行为无效");
    return config;
}
}

TemplateResult load_template(const std::filesystem::path& path, std::string* diagnostic) {
    if (diagnostic) diagnostic->clear();
    std::ifstream stream(path);
    if (!stream) {
        if (diagnostic) *diagnostic = "无法打开 AI 模板";
        return {AI_IO_ERROR};
    }
    try {
        const auto documents = YAML::LoadAll(stream);
        if (documents.size() != 1) {
            if (diagnostic) *diagnostic = "需要单个 AI 模板";
            return {AI_PARSE_ERROR};
        }
        return parse_template(documents.front(), diagnostic);
    } catch (const YAML::Exception& e) {
        if (diagnostic) *diagnostic = e.what();
        return {AI_PARSE_ERROR};
    }
}

TemplateResult parse_template(const YAML::Node& root, std::string* diagnostic) {
    if (diagnostic) diagnostic->clear();
    try {
        check_keys(root, {"schema_version", "id", "rule", "behaviors", "schedule"});
        Definition definition;
        definition.schema_version = read_number<std::uint32_t>(root["schema_version"]);
        definition.id = read_text(root["id"]);
        const auto valid_char = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        };
        if (definition.schema_version != 2 || definition.id.empty() || definition.id.size() > 63 ||
            !std::ranges::all_of(definition.id, valid_char))
            throw std::runtime_error("无效版本或 ID");
        definition.rule = read_rule(root["rule"]);

        // 只做感知或选敌时，宿主可以省略行为表。
        if (const auto rows = root["behaviors"]) {
            if (!rows.IsSequence() || rows.size() > UINT32_MAX) throw std::runtime_error("行为表格式无效");
            definition.behaviors.reserve(rows.size());
            for (const auto& row : rows) definition.behaviors.push_back(read_behavior(row));
        }
        if (const auto schedule = root["schedule"]) definition.schedule = read_schedule(schedule);
        return {AI_OK, std::move(definition)};
    } catch (const YAML::Exception& e) {
        if (diagnostic) *diagnostic = e.what();
    } catch (const std::runtime_error& e) {
        if (diagnostic) *diagnostic = e.what();
    }
    return {AI_PARSE_ERROR};
}
}
