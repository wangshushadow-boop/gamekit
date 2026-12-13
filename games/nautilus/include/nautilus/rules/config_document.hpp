#pragma once
#include <yaml-cpp/yaml.h>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace nautilus {
// 每个宿主持有独立的已发布文档。变更时只替换一个大类，其他大类共享只读节点。
using ConfigDocuments=std::map<std::string,YAML::Node,std::less<>>;
ConfigDocuments load_documents(const std::filesystem::path& root);
YAML::Node updated_document(const YAML::Node& original,std::string_view key,std::string_view yaml);
YAML::Node load_document(const std::filesystem::path& root,std::string_view category);
YAML::Node section(const YAML::Node& document,std::string_view key);
YAML::Node load_section(const std::filesystem::path& root,std::string_view key);
std::string config_category(std::string_view path);

// 同步装配/校验期间所有子系统读取同一候选快照。作用域结束后恢复外层读取上下文。
class ConfigScope {
public:
    ConfigScope(const std::filesystem::path& root,const ConfigDocuments& documents);
    ~ConfigScope();
    const auto& documents()const noexcept{return documents_;}
    ConfigScope(const ConfigScope&)=delete;
    ConfigScope& operator=(const ConfigScope&)=delete;
private:
    friend YAML::Node load_document(const std::filesystem::path&,std::string_view);
    const std::filesystem::path root_;
    const ConfigDocuments& documents_;
    const ConfigScope* previous_;
};

struct ConfigChange {
    std::string category;
    YAML::Node before,after;
    bool changed(std::string_view key)const;
};
}
