#include "gamekit/production/template_loader.hpp"
#include "gamekit/production/yaml.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <stdexcept>
#include <unordered_set>

namespace gamekit::production {
namespace {
void fields(const YAML::Node& node, std::unordered_set<std::string> keys) {
    if (!node.IsMap()) throw std::runtime_error("生产配置必须是映射");
    for (const auto& entry : node)
        if (!entry.first.IsScalar() || !keys.erase(entry.first.Scalar()))
            throw std::runtime_error("生产配置含未知或重复字段");
    if (!keys.empty()) throw std::runtime_error("生产配置缺少字段");
}
std::vector<Ingredient> ingredients(const YAML::Node& node) {
    if (!node.IsSequence()) throw std::runtime_error("配方材料必须是列表");
    std::vector<Ingredient> result;
    for (const auto& row : node) {
        fields(row, {"item", "quantity"});
        if (!row["item"].IsScalar()) throw std::runtime_error("物品编号无效");
        result.push_back({row["item"].Scalar(), row["quantity"].as<std::uint32_t>()});
    }
    return result;
}
}

Recipe parse_recipe(const YAML::Node& node) {
    fields(node, {"id", "inputs", "outputs", "duration_ms"});
    if (!node["id"].IsScalar()) throw std::runtime_error("配方编号无效");
    Recipe recipe{node["id"].Scalar(), ingredients(node["inputs"]), ingredients(node["outputs"]),
                  node["duration_ms"].as<Milliseconds>()};
    if (!recipe.valid()) throw std::runtime_error("配方内容非法");
    return recipe;
}

Recipe load_template(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("无法读取生产配方");
    const auto docs = YAML::LoadAll(input);
    if (docs.size() != 1) throw std::runtime_error("配方必须只有一个文档");
    const auto root = docs.front();
    fields(root, {"schema_version", "recipe"});
    if (root["schema_version"].as<unsigned>() != 1) throw std::runtime_error("配方版本不匹配");
    return parse_recipe(root["recipe"]);
}
}
