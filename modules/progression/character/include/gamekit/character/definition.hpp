#pragma once
#include "attributes.hpp"
#include "resources.hpp"
#include "types.hpp"

namespace gamekit::character {
// 字段与 YAML 定义逐级同名，成长从一级开始计算。
struct CharacterDefinition {
    std::uint32_t schema_version=1;
    std::string id;
    std::string name;
    std::string faction="neutral";
    Attributes attributes,growth;
    ResourceRules resources;
};

bool valid_definition(const CharacterDefinition& definition);
}
