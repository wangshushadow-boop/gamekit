#include "gamekit/character/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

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
        d.schema_version = read_number<std::uint32_t>(root["schema_version"]);
        d.id = read_text(root["id"]);
        d.name = read_text(root["name"]);
        if (root["faction"]) d.faction = read_text(root["faction"]);
        const auto a = root["attributes"];
        check_keys(a, {"max_health", "max_stamina", "attack", "defense", "movement_speed_mps"});
        d.attributes.max_health = read_number<float>(a["max_health"]);
        d.attributes.max_stamina = read_number<float>(a["max_stamina"]);
        d.attributes.attack = read_number<float>(a["attack"]);
        d.attributes.defense = read_number<float>(a["defense"]);
        d.attributes.movement_speed_mps = read_number<float>(a["movement_speed_mps"]);
        if (const auto p = root["presentation"]) {
            check_keys(p, {"asset_id"});
            if (p["asset_id"]) d.presentation.asset_id = read_text(p["asset_id"]);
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
