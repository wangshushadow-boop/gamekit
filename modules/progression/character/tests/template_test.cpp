#include "gamekit/character/template_loader.hpp"
#include "gamekit/character/character_manager.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace gamekit::character;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " << #expr << '\n'; std::exit(1); } } while (false)

int main(int argc, char** argv) {
    CHECK(argc == 3);
    const std::filesystem::path dir = argv[1], invalid = argv[2];
    std::string diagnostic;
    const auto infantry = load_template(dir / "example.yaml", &diagnostic);
    const auto archer = load_template(dir / "archer.yaml");
    CHECK(infantry && archer);
    CHECK(infantry.value.schema_version == 1 && infantry.value.id == "infantry_basic");
    CHECK(infantry.value.name == "基础步兵" && infantry.value.faction == "neutral");
    CHECK(infantry.value.attributes.at("max_health") == 100 && infantry.value.attributes.at("max_stamina") == 100);
    CHECK(infantry.value.attributes.at("attack") == 12 && infantry.value.attributes.at("defense") == 5);
    CHECK(infantry.value.attributes.at("movement_speed_mps") == 3.5f);
    CharacterManager manager;
    CHECK(manager.register_template(infantry.value) == CharacterError::none);
    CHECK(manager.register_template(archer.value) == CharacterError::none);
    CHECK(manager.create(1,"archer_basic")==CharacterError::none);

    const std::string valid = "schema_version: 1\nid: test\nname: Test\nattributes:\n"
        "  max_health: 100\n  max_stamina: 100\n  attack: 12\n  defense: 5\n  movement_speed_mps: 3.5\n";
    auto check_yaml = [&](std::string content, bool expected) {
        { std::ofstream stream(invalid); stream << content; CHECK(stream.good()); }
        auto result = load_template(invalid, &diagnostic);
        CHECK(static_cast<bool>(result) == expected);
        if (!expected) CHECK(!diagnostic.empty());
    };
    check_yaml(valid, true);
    check_yaml(valid + "resources: {shield: {capacity: missing, vital: false}}\n",false);
    check_yaml(valid + "growth: {missing: 2}\n",false);
    check_yaml(valid + "growth: {attack: 2, attack: 3}\n",false);
    check_yaml(valid + "unknown: 1\n", false);
    check_yaml(valid + "faction: null\n", false);
    check_yaml(valid + "faction: true\n", false);
    check_yaml(valid + "faction: \"true\"\n", true);
    check_yaml(valid + "id: duplicate\n", false);
    check_yaml(valid + "---\nid: second\n", false);
    check_yaml("schema_version: 1\nid: test\nname: Test\n", false);
    auto changed = valid;
    changed.replace(changed.find("max_health: 100"), 15, "max_health: -1");
    check_yaml(changed, false);
    changed = valid;
    changed.replace(changed.find("attack: 12"), 10, "attack: \"12\"");
    check_yaml(changed, false);
    changed = valid;
    changed.replace(changed.find("attack: 12"), 10, "attack: .nan");
    check_yaml(changed, false);
    changed = valid;
    changed.replace(changed.find("schema_version: 1"), 17, "schema_version: 2");
    check_yaml(changed, false);
    std::filesystem::remove(invalid);
    CHECK(load_template(invalid).error == CharacterError::io_error);
    std::cout << "YAML 配置测试通过\n";
}
