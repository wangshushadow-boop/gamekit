#pragma once
#include "nautilus/ecs/components/actor_profile.hpp"
#include "gamekit/character/template_loader.hpp"
#include <filesystem>
#include <map>

namespace nautilus {
struct ActorDefinition {
    ActorProfile profile;
    gamekit::character::CharacterDefinition stats;
};
using ActorDefinitions=std::map<std::string,ActorDefinition>;
ActorDefinitions load_actor_definitions(const std::filesystem::path& root);
}
