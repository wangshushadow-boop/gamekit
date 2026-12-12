#include "gamekit/equipment/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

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
}

Result<Layout> load_layout(const std::filesystem::path& path){
    std::ifstream stream(path);
    if(!stream)return {EquipmentError::io_error};
    try{
        auto docs=YAML::LoadAll(stream);
        if(docs.size()!=1)return {EquipmentError::parse_error};
        const auto& root=docs.front();
        check_keys(root,{"schema_version","slots"});
        if(read_number<uint32_t>(root["schema_version"])!=1||!root["slots"].IsSequence())
            return {EquipmentError::parse_error};
        Layout rules;
        for(const auto& node:root["slots"]){
            check_keys(node,{"name","categories"});
            if(!node["categories"].IsSequence())return {EquipmentError::parse_error};
            auto& slot=rules.emplace_back();
            slot.name=read_text(node["name"]);
            for(const auto& category:node["categories"])slot.categories.push_back(read_text(category));
        }
        if(valid_layout(rules))return {EquipmentError::none,std::move(rules)};
    }catch(const YAML::Exception&){return {EquipmentError::parse_error};}
    catch(const std::runtime_error&){return {EquipmentError::parse_error};}
    return {EquipmentError::parse_error};
}
Result<EquipmentDefinition> load_template(const std::filesystem::path& path, std::string* diagnostic) {
    if (diagnostic) diagnostic->clear();
    std::ifstream stream(path);
    if (!stream) {
        if (diagnostic) *diagnostic = "无法打开配置文件";
        return {EquipmentError::io_error};
    }
    try {
        const auto documents = YAML::LoadAll(stream);
        if (documents.size() != 1) throw std::runtime_error("每个文件必须恰好包含一个装备模板");
        const auto& root = documents.front();
        check_keys(root, {"schema_version", "id", "item_definition_id", "slot", "modifiers"});
        EquipmentDefinition d;
        d.schema_version = read_number<std::uint32_t>(root["schema_version"]);
        d.id = read_text(root["id"]);
        d.item_definition_id = read_text(root["item_definition_id"]);
        d.slot=read_text(root["slot"]);
        const auto modifiers=root["modifiers"];
        if(!modifiers.IsSequence())throw std::runtime_error("modifiers 必须是序列");
        for(const auto& node:modifiers){
            check_keys(node,{"attribute","operation","value"});
            const auto attribute=read_text(node["attribute"]),operation=read_text(node["operation"]);
            if((operation!="add" && operation!="multiply"))throw std::runtime_error("无效属性修正");
            d.modifiers.push_back({attribute,
                operation=="add"?ModifierOperation::add:ModifierOperation::multiply,
                read_number<float>(node["value"])});
        }
        if (!valid_definition(d)) throw std::runtime_error("装备字段值或配置版本无效");
        return {EquipmentError::none, std::move(d)};
    } catch (const YAML::Exception& e) {
        if (diagnostic) *diagnostic = e.what();
        return {EquipmentError::parse_error};
    } catch (const std::runtime_error& e) {
        if (diagnostic) *diagnostic = e.what();
        return {EquipmentError::parse_error};
    }
}
}
