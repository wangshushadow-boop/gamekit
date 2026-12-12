#pragma once
#include <cstdint>
#include <string>
#include <map>
#include <stdexcept>
#include <memory>
#include <vector>
#include <string_view>

namespace gamekit::character {

using CharacterId = std::uint64_t;

// 数值表按名称查找，快照共享只读版本。写入时只复制仍被快照引用的表。
class Attributes {
public:
    using Table=std::map<std::string,float,std::less<>>;
    Attributes()=default;
    Attributes(std::initializer_list<Table::value_type> init):data_(std::make_shared<Table>(init)){}
    const Table& entries()const noexcept{return *data_;}
    bool contains(std::string_view key)const{return entries().contains(key);}
    float at(std::string_view key)const{
        const auto it=entries().find(key);
        if(it==entries().end())throw std::out_of_range("未知数值键");
        return it->second;
    }
    void set(const std::string& key,float value){
        if(data_.use_count()!=1)data_=std::make_shared<Table>(*data_);
        data_->insert_or_assign(key,value);
    }
private:
    std::shared_ptr<Table> data_=std::make_shared<Table>();
};

struct ResourceRule {
    std::string capacity;
    bool vital=false;
    bool operator==(const ResourceRule&)const=default;
};
using ResourceRules=std::map<std::string,ResourceRule,std::less<>>;

// 字段与 YAML 一一对应；定义注册后不可修改。
struct CharacterDefinition {
    std::uint32_t schema_version = 1;
    std::string id;
    std::string name;
    std::string faction = "neutral";
    Attributes attributes,growth;
    ResourceRules resources;
};

struct Transform {
    float x = 0, y = 0, z = 0; // 米，右手系，Y 向上
    float yaw_rad = 0;          // 弧度，零朝向 +Z
};

enum class ModifierOperation { add, multiply };

struct Modifier {
    std::string source_id; // 来源，例如装备实例 ID
    std::string attribute;
    ModifierOperation operation = ModifierOperation::add;
    float value = 0;
};

enum class CharacterError {
    none, invalid_id, unknown_template, invalid_argument, duplicate_template,
    id_exhausted, invalid_state, parse_error, io_error
};

// 简单的值结果，不暴露内部存储。
template<class T> struct Result {
    CharacterError error = CharacterError::none;
    T value{};
    explicit operator bool() const noexcept { return error == CharacterError::none; }
};

struct CharacterSnapshot {
    CharacterId id = 0;
    std::string definition_id, name, faction;
    Transform transform;
    Attributes base_attributes, effective_attributes;
    Attributes resources;
    uint32_t level=1;
    bool alive = false;
};

struct ResourceChange {
    float current = 0;
    bool died = false; // 本次操作是否首次触发死亡
};

bool valid_definition(const CharacterDefinition& definition);
}
