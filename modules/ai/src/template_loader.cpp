#include "gamekit/ai/template_loader.hpp"
#include "gamekit/ai/ai_calculator.hpp"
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
}

Result<Definition> load_template(const std::filesystem::path& path,std::string* diagnostic){
    if(diagnostic)diagnostic->clear();
    std::ifstream stream(path);if(!stream)return {AI_IO_ERROR};
    try{
        auto docs=YAML::LoadAll(stream);if(docs.size()!=1)throw std::runtime_error("需要单个 AI 模板");
        const auto root=docs.front();check_keys(root,{"schema_version","id","rule","behaviors"});
        Definition d;d.schema_version=read_number<uint32_t>(root["schema_version"]);d.id=read_text(root["id"]);
        if(d.schema_version!=2||d.id.empty()||d.id.size()>63||!std::all_of(d.id.begin(),d.id.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';}))throw std::runtime_error("无效版本或 ID");
        const auto r=root["rule"];check_keys(r,{"radius_m","half_angle_deg","distance_weight","threat_weight","priority_weight","required_flags","excluded_flags","targeting"});
        auto flags=[&](const char* k){const auto v=read_number<double>(r[k]);if(!std::isfinite(v)||v<0||v>15||std::floor(v)!=v)throw std::runtime_error("无效标记");return static_cast<uint32_t>(v);};
        const auto strategy=read_text(r["targeting"]);
        const uint32_t targeting=strategy=="weighted"?AI_WEIGHTED:strategy=="nearest"?AI_NEAREST:
            strategy=="highest_threat"?AI_HIGHEST_THREAT:UINT32_MAX;
        d.rule={read_number<float>(r["radius_m"]),read_number<float>(r["half_angle_deg"]),read_number<float>(r["distance_weight"]),read_number<float>(r["threat_weight"]),read_number<float>(r["priority_weight"]),flags("required_flags"),flags("excluded_flags"),
            targeting};
        // 仅使用感知的模板无需携带行为表。
        if(const auto rows=root["behaviors"]){
            if(!rows.IsSequence()||rows.size()>UINT32_MAX)throw std::runtime_error("行为表格式无效");
            d.behaviors.reserve(rows.size());
            for(const auto& row:rows){
                check_keys(row,{"action","required_flags","excluded_flags","target","score"});
                const auto name=read_text(row["target"]);
                const uint32_t target=name=="any"?AI_TARGET_ANY:name=="none"?AI_TARGET_NONE:
                    name=="present"?AI_TARGET_PRESENT:name=="near"?AI_TARGET_NEAR:name=="far"?AI_TARGET_FAR:UINT32_MAX;
                Behavior b{read_number<uint32_t>(row["action"]),read_number<uint32_t>(row["required_flags"]),
                    read_number<uint32_t>(row["excluded_flags"]),target,read_number<float>(row["score"])};
                if(!valid_behavior(b))throw std::runtime_error("行为编号、条件或评分无效");
                d.behaviors.push_back(b);
            }
        }
        if(!valid_rule(d.rule))throw std::runtime_error("无效 AI 规则");
        return {AI_OK,std::move(d)};
    }catch(const YAML::Exception& e){if(diagnostic)*diagnostic=e.what();return {AI_PARSE_ERROR};}
    catch(const std::runtime_error& e){if(diagnostic)*diagnostic=e.what();return {AI_PARSE_ERROR};}
}
}
