#pragma once
#include <cstdint>
#include <string>

namespace gamekit::character {

using CharacterId = std::uint64_t;

// 字段与 YAML 中的 attributes 完全对应。
struct Attributes {
    float max_health = 100;
    float max_stamina = 100;
    float attack = 0;
    float defense = 0;
    float movement_speed_mps = 0;
};

struct Presentation {
    std::string asset_id; // 美术资源 ID
};

// 字段与 YAML 一一对应；定义注册后不可修改。
struct CharacterDefinition {
    std::uint32_t schema_version = 1;
    std::string id;
    std::string name;
    std::string faction = "neutral";
    Attributes attributes;
    Presentation presentation;
};

struct Transform {
    float x = 0, y = 0, z = 0; // 米，右手系，Y 向上
    float yaw_rad = 0;          // 弧度，零朝向 +Z
};

enum class Attribute { max_health, max_stamina, attack, defense, movement_speed_mps };
enum class ModifierOperation { add, multiply };

struct Modifier {
    std::string source_id; // 来源，例如装备实例 ID
    Attribute attribute = Attribute::attack;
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
    Presentation presentation;
    Transform transform;
    Attributes base_attributes, effective_attributes;
    float health = 0, stamina = 0;
    bool alive = false;
};

struct HealthChange {
    float health = 0;
    bool died = false; // 本次操作是否首次触发死亡
};

bool valid_definition(const CharacterDefinition& definition);
}
