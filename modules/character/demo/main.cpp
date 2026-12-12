#include "gamekit/character/character_manager.hpp"
#include "gamekit/character/template_loader.hpp"
#include <iostream>
#include <utility>

using namespace gamekit::character;
int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "用法: character_demo <模板目录>\n";
        return 1;
    }
    CharacterManager manager;
    for (const auto* file : {"example.yaml", "archer.yaml"}) {
        std::string diagnostic;
        auto result = load_template(std::filesystem::path(argv[1]) / file, &diagnostic);
        if (!result || manager.register_template(std::move(result.value)) != CharacterError::none) {
            std::cerr << "加载失败: " << file << ' ' << diagnostic << '\n';
            return 1;
        }
    }
    auto infantry = manager.create("infantry_basic", "blue");
    auto archer = manager.create("archer_basic", "red");
    if (!infantry || !archer) return 1;
    const auto id = infantry.value;
    if (manager.set_modifier(id, {"iron_sword", "attack", ModifierOperation::add, 8}) != CharacterError::none) return 1;
    auto show = [&](CharacterId character) {
        auto result = manager.get_snapshot(character);
        if (!result) return;
        const auto& s = result.value;
        std::cout << s.name << " ID=" << s.id << " 阵营=" << s.faction
                  << " 生命=" << s.resources.at("health") << " 攻击=" << s.effective_attributes.at("attack")
                  << " 存活=" << s.alive << '\n';
    };
    show(id);
    show(archer.value);
    if (!manager.apply_resource_delta(id,"health", -30)) return 1;
    show(id);
    auto death = manager.apply_resource_delta(id,"health", -1000);
    if (!death || !death.value.died) return 1;
    show(id);
    return manager.destroy(id) == CharacterError::none ? 0 : 1;
}
