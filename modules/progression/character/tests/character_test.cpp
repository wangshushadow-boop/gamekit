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
    definition.attributes={{"max_health",100},{"max_stamina",100},{"attack",12},{"defense",5},{"movement_speed_mps",3.5f}};
    definition.resources={{"health",{"max_health",true}},{"stamina",{"max_stamina",false}}};
    CharacterDefinition robot;
    robot.id="robot";robot.name="机器人";
    robot.attributes={{"power",3},{"capacity",9}};
    robot.resources={{"battery",{"capacity",true}}};
    robot.growth={{"power",2}};
    CharacterManager custom;
    CHECK(custom.register_template(robot)==CharacterError::none);
    constexpr CharacterId unit=42;
    CHECK(custom.create(unit,robot.id)==CharacterError::none);
    CHECK(custom.set_level(unit,4)==CharacterError::none);
    CHECK(custom.set_level(unit,0)==CharacterError::invalid_argument);
    CHECK(custom.get_snapshot(unit).value.effective_attributes.at("power")==9);
    CHECK(custom.apply_resource_delta(unit,"battery",-4).value.current==5);
    auto save=custom.capture(unit).value;
    CHECK(custom.apply_resource_delta(unit,"battery",-8).value.died);
    CHECK(custom.destroy(unit)==CharacterError::none);
    auto invalid=save;invalid.resources.set("battery",10);
    CHECK(save.resources.at("battery")==5&&invalid.resources.at("battery")==10);
    CharacterError restore_error{};
    CHECK(!custom.restore(invalid,&restore_error)&&restore_error==CharacterError::invalid_argument);
    CHECK(custom.restore(save,&restore_error)&&restore_error==CharacterError::none);
    CHECK(custom.get_snapshot(unit).value.resources.at("battery")==5);
    // 同一快照可在独立管理器中按当前模板重算属性，资源仍取存档中的值。
    CharacterManager alternative;
    auto revised=robot;
    revised.growth.set("power",3);
    CHECK(alternative.register_template(revised)==CharacterError::none&&alternative.restore(save));
    CHECK(alternative.get_snapshot(unit).value.effective_attributes.at("power")==12);
    CHECK(alternative.apply_resource_delta(unit,"battery",-1).value.current==4);
    CHECK(custom.get_snapshot(unit).value.effective_attributes.at("power")==9);
    CHECK(custom.get_snapshot(unit).value.resources.at("battery")==5);
    CHECK(!custom.restore(save,&restore_error)&&restore_error==CharacterError::duplicate_id);

    // 修改模板时保留已有等级、修正和资源，扩容不补充，缩容按最终值夹紧。
    CHECK(custom.config("missing").error==CharacterError::unknown_template);
    CHECK(custom.set_modifier(unit,{"pack","capacity",ModifierOperation::add,1})==CharacterError::none);
    auto next=custom.config(robot.id).value;
    next.attributes.set("capacity",12);
    next.growth.set("power",3);
    CHECK(custom.validate_config(next)==CharacterError::none);
    CHECK(custom.config(robot.id).value.attributes.at("capacity")==9);
    CHECK(custom.get_snapshot(unit).value.effective_attributes.at("power")==9);
    CHECK(custom.apply_config(next)==CharacterError::none);
    const auto expanded=custom.get_snapshot(unit).value;
    CHECK(expanded.level==4&&expanded.effective_attributes.at("power")==12);
    CHECK(expanded.effective_attributes.at("capacity")==13&&expanded.resources.at("battery")==5);
    CHECK(custom.create(43,robot.id)==CharacterError::none);
    CHECK(custom.get_snapshot(43).value.resources.at("battery")==12);
    next.attributes.set("capacity",3);
    CHECK(custom.apply_config(next)==CharacterError::none);
    CHECK(custom.get_snapshot(unit).value.resources.at("battery")==4);
    CHECK(custom.get_snapshot(43).value.resources.at("battery")==3);
    CHECK(expanded.resources.at("battery")==5);

    // 后一个角色成长后属性为负时，前一个角色的候选值也必须丢弃。
    CHECK(custom.set_level(43,5)==CharacterError::none);
    next.attributes.set("capacity",2);
    next.growth.set("power",-1);
    CHECK(custom.validate_config(next)==CharacterError::invalid_argument);
    CHECK(custom.apply_config(next)==CharacterError::invalid_argument);
    CHECK(custom.config(robot.id).value.attributes.at("capacity")==3);
    CHECK(custom.get_snapshot(unit).value.resources.at("battery")==4);
    CHECK(custom.get_snapshot(43).value.resources.at("battery")==3);
    next=custom.config(robot.id).value;
    next.resources.at("battery").vital=false;
    CHECK(custom.apply_config(next)==CharacterError::invalid_argument);
    CHECK(custom.config(robot.id).value.resources.at("battery").vital);

    CHECK(manager.register_template(definition)==CharacterError::none);
    CHECK(manager.register_template(definition)==CharacterError::duplicate_template);
    constexpr CharacterId id=42;
    constexpr std::array<CharacterId,3> batch{7,99,std::numeric_limits<CharacterId>::max()};
    CHECK(manager.create(0,definition.id)==CharacterError::invalid_id);
    CHECK(manager.create(id,"missing")==CharacterError::unknown_template);
    CHECK(manager.create_batch(batch,"missing")==CharacterError::unknown_template);
    CHECK(manager.create(id,definition.id,"blue")==CharacterError::none);
    CHECK(manager.create(id,definition.id)==CharacterError::duplicate_id);
    CHECK(manager.create_batch(std::array<CharacterId,2>{7,7},definition.id)==CharacterError::duplicate_id);
    CHECK(manager.create_batch(std::array<CharacterId,2>{7,id},definition.id)==CharacterError::duplicate_id);
    CHECK(manager.size()==1&&!manager.get_snapshot(7));
    CHECK(manager.create_batch(batch,definition.id)==CharacterError::none&&manager.size()==4);
    CHECK(manager.destroy(batch[1])==CharacterError::none);
    const auto snapshots=manager.get_snapshots(std::array{id,batch[1],batch[2]});
    CHECK(snapshots.size()==3&&snapshots[0]&&!snapshots[1]&&snapshots[2]);
    CHECK(snapshots[0].value.faction=="blue"&&snapshots[2].value.id==batch[2]);

    // 同一批次只按最终容量夹紧。校验和失败分支均不发布候选值。
    const auto other=batch[0];
    std::array changes{
        ModifierUpdate{other,"a",{{"a","max_health",ModifierOperation::add,-50}}},
        ModifierUpdate{other,"b",{{"b","max_health",ModifierOperation::add,60}}}
    };
    CHECK(manager.replace_modifiers_batch(changes,true)==CharacterError::none);
    CHECK(manager.get_snapshot(other).value.effective_attributes.at("max_health")==100);
    CHECK(manager.replace_modifiers_batch(changes,false)==CharacterError::none);
    CHECK(manager.get_snapshot(other).value.resources.at("health")==100);
    changes[0].modifiers.clear();
    changes[1].id=0;
    CHECK(manager.replace_modifiers_batch(changes,false)==CharacterError::invalid_id);
    CHECK(manager.get_snapshot(other).value.effective_attributes.at("max_health")==110);

    // 同来源替换、不同来源叠加、先加后乘。
    CHECK(manager.set_modifier(id, {"sword", "attack", ModifierOperation::add, 8}) == CharacterError::none);
    CHECK(manager.set_modifier(id, {"sword", "attack", ModifierOperation::add, 10}) == CharacterError::none);
    CHECK(manager.set_modifier(id, {"buff", "attack", ModifierOperation::multiply, 2}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.at("attack") == 44);
    CHECK(manager.remove_modifiers(id, "sword") == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.at("attack") == 24);
    CHECK(manager.set_modifier(id, {"buff", "attack", ModifierOperation::multiply, 0}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.at("attack") == 0);
    CHECK(manager.remove_modifiers(id, "buff") == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.effective_attributes.at("attack") == 12);

    const auto inf = std::numeric_limits<float>::infinity();
    CHECK(manager.set_modifier(id, {"bad", "attack", ModifierOperation::add, inf}) == CharacterError::invalid_argument);
    CHECK(manager.get_snapshot(id).value.effective_attributes.at("attack") == 12);
    CHECK(!manager.apply_resource_delta(id,"health", inf));

    // 最大值下降只夹紧，不自动补满。
    CHECK(manager.set_modifier(id, {"weak", "max_health", ModifierOperation::add, -50}) == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.resources.at("health") == 50);
    CHECK(manager.remove_modifiers(id, "weak") == CharacterError::none);
    CHECK(manager.get_snapshot(id).value.resources.at("health") == 50);
    CHECK(manager.apply_resource_delta(id,"health", 200).value.current == 100);
    CHECK(manager.apply_resource_delta(id,"stamina", -200).value.current == 0);
    CHECK(manager.apply_resource_delta(id,"stamina", 200).value.current == 100);
    const auto death = manager.apply_resource_delta(id,"health", -200);
    CHECK(death && death.value.died && death.value.current == 0);
    CHECK(!manager.apply_resource_delta(id,"health", 1));
    CHECK(!manager.apply_resource_delta(id,"stamina", 1));
    CHECK(!manager.get_snapshot(id).value.alive);
    CHECK(manager.destroy(id) == CharacterError::none);
    CHECK(!manager.get_snapshot(id));
    CHECK(manager.create(id,definition.id)==CharacterError::none);
    CHECK(manager.get_snapshot(id).value.alive);
    std::cout << "角色核心测试通过\n";
}
