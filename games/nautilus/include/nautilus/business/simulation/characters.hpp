#pragma once

#include "gamekit/profession/profession.hpp"
#include "nautilus/rules/game_rules.hpp"
#include <map>
#include <optional>

namespace YAML { class Node; }

namespace nautilus::business::simulation::characters {

enum class LifeState {alive,downed,dead};

struct CharacterView {
    uint64_t character_id,entity_id,owner_id;
    double hp;
    std::optional<double> stamina;
    LifeState life_state;
    bool eligible;
};

bool can_control(const WorldDirectory&,ControlAccess,uint64_t player,uint64_t character)noexcept;
uint64_t choose_character(const WorldDirectory&,uint64_t player)noexcept;
std::optional<CharacterView> control_view(const WorldDirectory&,ControlAccess,uint64_t player,
    uint64_t character,const CharacterData&,double rescue_remaining_s)noexcept;

// 救援期与重生延迟分别计时。救援动作的距离和队伍资格由调用方复核。
std::optional<LifeState> life_state(double hp,double rescue_remaining_s)noexcept;
bool can_rescue(const CharacterView& rescuer,const CharacterView& target)noexcept;
bool can_respawn(LifeState state,double respawn_remaining_s)noexcept;

// 职业进度跟随持久角色。已确认的练习按角色和职业分别递增序号。
class Service {
public:
    bool practice(const WorldDirectory&,uint64_t character,gamekit::profession::Definition definition,
                  int64_t amount,uint64_t serial);
    std::optional<gamekit::profession::Progress> progress(uint64_t character,uint64_t profession)const noexcept;
    void erase(uint64_t character);
    YAML::Node save()const;
    bool restore(const YAML::Node&);
    bool valid_for(const WorldDirectory&)const noexcept;
private:
    struct Record {
        gamekit::profession::ProfessionSet skills;
        int64_t amount;
        uint64_t serial;
    };
    std::map<std::pair<uint64_t,uint64_t>,Record> records_;
};

} // namespace nautilus::business::simulation::characters
