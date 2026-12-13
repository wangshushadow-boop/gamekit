#include "gamekit/economy/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <charconv>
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
    if (!node.IsScalar() || (node.Tag() != "?" && node.Tag() != "tag:yaml.org,2002:int"))
        throw std::runtime_error("字段必须为无符号十进制整数");
    const auto& text = node.Scalar();
    T value{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end) throw std::runtime_error("整数格式无效或超出范围");
    return value;
}
}

MarketDefinition parse_template(const YAML::Node& root) {
    check_keys(root, {"schema_version", "id", "currency_id", "quotes"});
    MarketDefinition market;
    market.schema_version = read_number<uint32_t>(root["schema_version"]);
    market.id = read_text(root["id"]);
    market.currency_id = read_text(root["currency_id"]);
    const auto quotes = root["quotes"];
    if (!quotes.IsSequence()) throw std::runtime_error("quotes 必须为数组");
    for (const auto& quote : quotes) {
        check_keys(quote, {"item_definition_id", "buy_price_minor", "sell_price_minor"});
        market.quotes.push_back({read_text(quote["item_definition_id"]),
                                 read_number<Amount>(quote["buy_price_minor"]),
                                 read_number<Amount>(quote["sell_price_minor"])});
    }
    if (!valid_market(market)) throw std::runtime_error("市场定义无效");
    return market;
}

Result<MarketDefinition> load_template(const std::filesystem::path& path,std::string* diagnostic){
    if(diagnostic)diagnostic->clear();
    std::ifstream stream(path);
    if(!stream){
        if(diagnostic)*diagnostic="无法打开市场模板";
        return {ECONOMY_IO_ERROR};
    }
    try{
        const auto docs=YAML::LoadAll(stream);
        if(docs.size()!=1)throw std::runtime_error("每个文件必须恰好包含一个市场");
        return {ECONOMY_OK,parse_template(docs.front())};
    }catch(const YAML::Exception& e){if(diagnostic)*diagnostic=e.what();return {ECONOMY_PARSE_ERROR};}
    catch(const std::runtime_error& e){if(diagnostic)*diagnostic=e.what();return {ECONOMY_PARSE_ERROR};}
}
}
