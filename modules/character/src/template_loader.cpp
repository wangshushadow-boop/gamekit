#include "gamekit/character/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace gamekit::character {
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
}

Result<CharacterDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic) {
    if (diagnostic) diagnostic->clear();
    std::ifstream stream(path);
    if (!stream) {
        if (diagnostic) *diagnostic = "无法打开配置文件";
        return {CharacterError::io_error};
    }
    try {
        const auto documents = YAML::LoadAll(stream);
        if (documents.size() != 1) throw std::runtime_error("每个文件必须恰好包含一个角色模板");
        const auto& root = documents.front();
        check_keys(root, {"schema_version", "id", "name", "faction", "attributes", "presentation"});
        CharacterDefinition d;
        d.schema_version = root["schema_version"].as<std::uint32_t>();
        d.id = root["id"].as<std::string>();
        d.name = root["name"].as<std::string>();
        if (root["faction"]) d.faction = root["faction"].as<std::string>();
        const auto a = root["attributes"];
        check_keys(a, {"max_health", "max_stamina", "attack", "defense", "movement_speed_mps"});
        d.attributes.max_health = a["max_health"].as<float>();
        d.attributes.max_stamina = a["max_stamina"].as<float>();
        d.attributes.attack = a["attack"].as<float>();
        d.attributes.defense = a["defense"].as<float>();
        d.attributes.movement_speed_mps = a["movement_speed_mps"].as<float>();
        if (const auto p = root["presentation"]) {
            check_keys(p, {"asset_id"});
            if (p["asset_id"]) d.presentation.asset_id = p["asset_id"].as<std::string>();
        }
        if (!valid_definition(d)) throw std::runtime_error("角色字段值或配置版本无效");
        return {CharacterError::none, std::move(d)};
    } catch (const YAML::Exception& e) {
        if (diagnostic) *diagnostic = e.what();
        return {CharacterError::parse_error};
    } catch (const std::runtime_error& e) {
        if (diagnostic) *diagnostic = e.what();
        return {CharacterError::parse_error};
    }
}
}
