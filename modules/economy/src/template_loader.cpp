#include "gamekit/economy/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace gamekit::economy {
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

Result<MarketDefinition> load_template(const std::filesystem::path& path,std::string* diagnostic){
    if(diagnostic)diagnostic->clear();
    std::ifstream stream(path);if(!stream)return {ECONOMY_IO_ERROR};
    try{
        const auto docs=YAML::LoadAll(stream);
        if(docs.size()!=1)throw std::runtime_error("每个文件必须恰好包含一个市场");
        const auto root=docs.front();
        check_keys(root,{"schema_version","id","currency_id","quotes"});
        MarketDefinition m;
        m.schema_version=read_number<uint32_t>(root["schema_version"]);
        m.id=read_text(root["id"]);m.currency_id=read_text(root["currency_id"]);
        const auto quotes=root["quotes"];
        if(!quotes.IsSequence())throw std::runtime_error("quotes 必须为数组");
        auto price=[](const YAML::Node& n){
            if(!n.IsScalar()||n.Scalar().empty()||!std::all_of(n.Scalar().begin(),n.Scalar().end(),[](char c){return c>='0'&&c<='9';}))
                throw std::runtime_error("价格必须为非负十进制整数");
            return read_number<uint64_t>(n);
        };
        for(const auto& q:quotes){
            check_keys(q,{"item_definition_id","buy_price_minor","sell_price_minor"});
            m.quotes.push_back({read_text(q["item_definition_id"]),price(q["buy_price_minor"]),price(q["sell_price_minor"])});
        }
        if(!valid_market(m))throw std::runtime_error("市场定义无效");
        return {ECONOMY_OK,std::move(m)};
    }catch(const YAML::Exception& e){if(diagnostic)*diagnostic=e.what();return {ECONOMY_PARSE_ERROR};}
    catch(const std::runtime_error& e){if(diagnostic)*diagnostic=e.what();return {ECONOMY_PARSE_ERROR};}
}
}
