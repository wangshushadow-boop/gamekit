#include "gamekit/equipment/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace gamekit::equipment {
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

template<class T, class Parse>
Result<T> read_document(const std::filesystem::path& path, std::string* diagnostic, Parse parse) {
    if (diagnostic) diagnostic->clear();
    std::ifstream stream(path);
    if (!stream) {
        if (diagnostic) *diagnostic = "无法打开配置文件";
        return {EquipmentError::io_error};
    }
    try {
        const auto documents = YAML::LoadAll(stream);
        if (documents.size() != 1) throw std::runtime_error("配置文件必须只包含一个文档");
        return {EquipmentError::none, parse(documents.front())};
    } catch (const YAML::Exception& e) {
        if (diagnostic) *diagnostic = e.what();
    } catch (const std::runtime_error& e) {
        if (diagnostic) *diagnostic = e.what();
    }
    return {EquipmentError::parse_error};
}

void check_version(const YAML::Node& root) {
    const auto version = root["schema_version"];
    if (!version.IsScalar() || version.Scalar() != "1" || read_number<std::uint32_t>(version) != 1)
        throw std::runtime_error("不支持的配置版本");
}
}

Result<Layout> load_layout(const std::filesystem::path& path, std::string* diagnostic) {
    return read_document<Layout>(path, diagnostic, [](const YAML::Node& root) {
        check_keys(root, {"schema_version", "slots"});
        check_version(root);
        if (!root["slots"].IsSequence()) throw std::runtime_error("槽位必须是序列");
        Layout layout;
        for (const auto& node : root["slots"]) {
            check_keys(node, {"name", "categories"});
            if (!node["categories"].IsSequence()) throw std::runtime_error("类别必须是序列");
            auto& slot = layout.emplace_back();
            slot.name = read_text(node["name"]);
            for (const auto& category : node["categories"]) slot.categories.push_back(read_text(category));
        }
        if (!valid_layout(layout)) throw std::runtime_error("槽位或类别为空、重复或非法");
        return layout;
    });
}

Result<EquipmentDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic) {
    return read_document<EquipmentDefinition>(path, diagnostic, [](const YAML::Node& root) {
        check_keys(root, {"schema_version", "id", "item_definition_id", "slot", "modifiers"});
        check_version(root);
        EquipmentDefinition d;
        d.id = read_text(root["id"]);
        d.item_definition_id = read_text(root["item_definition_id"]);
        d.slot = read_text(root["slot"]);
        if (!root["modifiers"].IsSequence()) throw std::runtime_error("修正项必须是序列");
        for (const auto& node : root["modifiers"]) {
            check_keys(node, {"attribute", "operation", "value"});
            const auto op = read_text(node["operation"]);
            if (op != "add" && op != "multiply") throw std::runtime_error("无效属性修正");
            d.modifiers.push_back({read_text(node["attribute"]),
                op == "add" ? ModifierOperation::add : ModifierOperation::multiply,
                read_number<float>(node["value"])});
        }
        if (!valid_definition(d)) throw std::runtime_error("装备定义或修正项非法");
        return d;
    });
}
}