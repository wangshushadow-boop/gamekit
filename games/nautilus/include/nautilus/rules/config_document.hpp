#pragma once
#include <yaml-cpp/yaml.h>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace nautilus {
// 源文档保留继承关系，业务只读已展开的规则。候选快照共享未受影响的只读节点。
using DocumentMap=std::map<std::string,YAML::Node,std::less<>>;
struct ConfigDocuments {
    DocumentMap sources;
    DocumentMap rules;
    std::string reload(const std::filesystem::path& root,std::string_view path);
    std::string update(std::string_view key,std::string_view yaml);
};
ConfigDocuments load_documents(const std::filesystem::path& root);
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
    friend ConfigDocuments load_documents(const std::filesystem::path&);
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
