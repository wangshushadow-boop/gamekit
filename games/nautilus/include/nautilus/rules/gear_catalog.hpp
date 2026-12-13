#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <functional>
namespace YAML { class Node; }
namespace nautilus {
// 持久化/跨系统语义使用 definition_id；运行时索引从目录加载，0 为无装备。
struct GearDefinition {
    std::string definition_id,visual,icon,blade;
    bool starter=false,starter_equip=false;
};
class GearCatalog {
public:
    static GearCatalog load(const std::filesystem::path& root);
    static GearCatalog parse(const YAML::Node& equipment);
    int index(std::string_view definition)const noexcept;
    size_t size()const noexcept{return rows_.size();}
    const GearDefinition& at(size_t i)const{return rows_.at(i);}
private:
    struct TextHash {using is_transparent=void;size_t operator()(std::string_view value)const noexcept{return std::hash<std::string_view>{}(value);}};
    std::unordered_map<std::string,int,TextHash,std::equal_to<>> indices_;
    std::vector<GearDefinition> rows_;
};
}
