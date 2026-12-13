#pragma once
#include "nautilus/rules/config_document.hpp"
#include "gamekit/character/template_loader.hpp"

namespace nautilus {
inline auto load_character_template(const std::filesystem::path& root,std::string_view name){
    return gamekit::character::parse_template(load_section(root,"progression.character."+std::string(name)));
}
}
