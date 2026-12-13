#include "gamekit/combat/template_loader.hpp"
#include "gamekit/combat/rule.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace gamekit::combat {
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

TemplateResult load_template(const std::filesystem::path& path,std::string* diagnostic){
    if(diagnostic)diagnostic->clear();
    std::ifstream stream(path);
    if(!stream){if(diagnostic)*diagnostic="无法打开配置文件";return {COMBAT_IO_ERROR};}
    try{
        const auto documents=YAML::LoadAll(stream);
        if(documents.size()!=1){
            if(diagnostic)*diagnostic="每个文件必须恰好包含一个战斗规则";
            return {COMBAT_PARSE_ERROR};
        }
        return parse_template(documents.front(),diagnostic);
    }catch(const YAML::Exception& e){if(diagnostic)*diagnostic=e.what();return {COMBAT_PARSE_ERROR};}
}

TemplateResult parse_template(const YAML::Node& root,std::string* diagnostic){
    if(diagnostic)diagnostic->clear();
    try{
        check_keys(root,{"schema_version","id","rule"});
        CombatDefinition d;
        d.schema_version=read_number<std::uint32_t>(root["schema_version"]);
        d.id=read_text(root["id"]);
        if(d.schema_version!=1||d.id.empty()||d.id.size()>63||
            !std::all_of(d.id.begin(),d.id.end(),[](char c){
                return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-';
            }))throw std::runtime_error("配置版本或规则 ID 无效");
        const auto r=root["rule"];
        check_keys(r,{"stages","mitigation","defense_rule","armor_scale","range_m","half_angle_deg","hit_probability","damage_multiplier","critical_rate","critical_multiplier"});
        if(!r["stages"].IsSequence()||!r["mitigation"].IsSequence()||r["mitigation"].size()>3)
            throw std::runtime_error("战斗阶段必须是序列");
        for(const auto& node:r["stages"]){
            const auto name=read_text(node);
            const auto bit=name=="hit"?COMBAT_CHECK_HIT:name=="scale"?COMBAT_SCALE_DAMAGE:
                           name=="critical"?COMBAT_CRITICAL:0;
            if(!bit||(d.rule.stages&bit))throw std::runtime_error("未知或重复攻击阶段");
            d.rule.stages|=bit;
        }
        size_t index=0;
        for(const auto& node:r["mitigation"]){
            const auto name=read_text(node);
            const auto stage=name=="armor"?COMBAT_ARMOR:name=="resistance"?COMBAT_RESISTANCE:
                             name=="block"?COMBAT_BLOCK:0;
            if(!stage)throw std::runtime_error("未知减伤阶段");
            d.rule.mitigation[index++]=stage;
        }
        const auto defense=read_text(r["defense_rule"]);
        if(defense=="attack_minus_defense")d.rule.defense_rule=COMBAT_ATTACK_MINUS_DEFENSE;
        else if(defense=="armor_ratio")d.rule.defense_rule=COMBAT_ARMOR_RATIO;
        else throw std::runtime_error("未知防御计算规则");
        d.rule.armor_scale=read_number<float>(r["armor_scale"]);
        d.rule.range_m=read_number<float>(r["range_m"]);
        d.rule.half_angle_deg=read_number<float>(r["half_angle_deg"]);
        d.rule.hit_probability=read_number<float>(r["hit_probability"]);
        d.rule.damage_multiplier=read_number<float>(r["damage_multiplier"]);
        d.rule.critical_rate=read_number<float>(r["critical_rate"]);
        d.rule.critical_multiplier=read_number<float>(r["critical_multiplier"]);
        if(!valid_rule(d.rule))throw std::runtime_error("战斗规则数值无效");
        return {COMBAT_OK,std::move(d)};
    }catch(const YAML::Exception& e){if(diagnostic)*diagnostic=e.what();return {COMBAT_PARSE_ERROR};}
    catch(const std::runtime_error& e){if(diagnostic)*diagnostic=e.what();return {COMBAT_PARSE_ERROR};}
}
}
