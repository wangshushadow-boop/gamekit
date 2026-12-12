#include "gamekit/character/character_manager.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace gamekit::character;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " << #expr << '\n'; std::exit(1); } } while (false)

int main() {
    CharacterManager manager;
    CharacterDefinition definition;
    definition.id = "infantry_basic";
    definition.name = "基础步兵";
    definition.attributes = {100, 100, 12, 5, 3.5f};
    CharacterManager external;
    CHECK(external.register_template(definition) == CharacterError::none);
    CHECK(!external.create_with_id(0,definition.id));
    CHECK(external.create_with_id(42,definition.id).value == 42);
    CHECK(!external.create_with_id(42,definition.id));
    CHECK(external.create_with_id(7,definition.id));
    CHECK(external.create(definition.id).value == 43);
    CHECK(external.create_with_id(std::numeric_limits<CharacterId>::max(),definition.id));
    CHECK(external.create(definition.id).error == CharacterError::id_exhausted);
    CHECK(manager.register_template(definition) == CharacterError::none);
    CHECK(manager.register_template(definition) == CharacterError::duplicate_template);
    CHECK(!manager.create("missing"));
    CHECK(!manager.create_batch("missing", 5));
    CHECK(manager.size() == 0);
    auto first = manager.create(definition.id, "blue", {1, 0, 2, 0});
    CHECK(first);
    const auto id = first.value;
    auto batch = manager.create_batch(definition.id, 3);
    CHECK(batch && batch.value.size() == 3 && manager.size() == 4);
    CHECK(manager.destroy(batch.value[1]) == CharacterError::none);
    CHECK(!manager.get_snapshot(batch.value[1]));
    CHECK(manager.get_snapshot(batch.value[2]));
    const auto snapshots = manager.get_snapshots(std::array{id, batch.value[1], batch.value[2]});
    CHECK(snapshots.size() == 3 && snapshots[0] && !snapshots[1] && snapshots[2]);
    CHECK(snapshots[0].value.faction == "blue" && snapshots[0].value.transform.x == 1);

    // 同来源替换、不同来源叠加、先加后乘。
    CHECK(manager.set_modifier(id, {"sword", Attribute::attack, ModifierOperation::add, 8}) == CharacterError::none);
    CHECK(manager.set_modifier(id, {"sword", Attribute::attack, ModifierOperation::add, 10}) == CharacterError::none);
    CHECK(manager.set_modifier(id, {"buff", Attribute::attack, ModifierOperation::multiply, 2}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.attack == 44);
    CHECK(manager.remove_modifiers(id, "sword") == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.attack == 24);
    CHECK(manager.set_modifier(id, {"buff", Attribute::attack, ModifierOperation::multiply, 0}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.attack == 0);
    CHECK(manager.remove_modifiers(id, "buff") == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.attack == 12);

    const auto inf = std::numeric_limits<float>::infinity();
    CHECK(manager.set_modifier(id, {"bad", Attribute::attack, ModifierOperation::add, inf}) == CharacterError::invalid_argument);
    CHECK(manager.get_snapshot(id).value.effective_attributes.attack == 12);
    CHECK(!manager.apply_health_delta(id, inf));
    CHECK(manager.set_transform(id, {inf, 0, 0, 0}) == CharacterError::invalid_argument);
    CHECK(manager.set_transform(id, {3, 0, 0, 1}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.transform.x == 3);

    // 最大值下降只夹紧，不自动补满。
    CHECK(manager.set_modifier(id, {"weak", Attribute::max_health, ModifierOperation::add, -50}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.health == 50);
    CHECK(manager.remove_modifiers(id, "weak") == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.health == 50);
    CHECK(manager.apply_health_delta(id, 200).value.health == 100);
    CHECK(manager.apply_stamina_delta(id, -200).value == 0);
    CHECK(manager.apply_stamina_delta(id, 200).value == 100);
    const auto death = manager.apply_health_delta(id, -200);
    CHECK(death && death.value.died && death.value.health == 0);
    CHECK(!manager.apply_health_delta(id, 1));
    CHECK(!manager.apply_stamina_delta(id, 1));
    CHECK(manager.set_transform(id, {}) == CharacterError::invalid_state);
    CHECK(!manager.get_snapshot(id).value.alive);
    CHECK(manager.destroy(id) == CharacterError::none);
    auto replacement = manager.create(definition.id);
    CHECK(replacement && replacement.value > id && !manager.get_snapshot(id));
    std::cout << "角色核心测试通过\n";
}
