#pragma once
#include "gamekit/character/definition.hpp"
#include "gamekit/character/modifiers.hpp"
#include <span>

namespace gamekit::character::detail {
bool valid_identifier(std::string_view key);
bool representable(double value);
bool grow(const CharacterDefinition& definition,std::uint32_t level,Attributes& base);
void upsert(std::vector<Modifier>& modifiers,Modifier modifier);
bool replace_source(std::vector<Modifier>& modifiers,std::string_view source,std::span<const Modifier> values);
bool apply_modifiers(std::vector<Modifier>& modifiers,const Attributes& base,Attributes& effective);
bool update_capacities(const ResourceRules& rules,const Attributes& base,Attributes& effective,Attributes& resources);
bool valid_resources(const ResourceRules& rules,const Attributes& effective,const Attributes& saved);
bool alive(const ResourceRules& rules,const Attributes& resources);
Result<ResourceChange> change_resource(const ResourceRules& rules,const Attributes& effective,
                                       Attributes& resources,std::string_view key,float delta);
}
