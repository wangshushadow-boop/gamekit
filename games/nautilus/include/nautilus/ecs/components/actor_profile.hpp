#pragma once
#include "nautilus/entity_types.hpp"
#include "nautilus/nautilus_api.h"
#include <string>

namespace nautilus {
enum class AIBehavior {tactical,forage,pursuit,idle};

struct BehaviorProfile {
    std::string id;
    AIBehavior algorithm=AIBehavior::tactical;
    double roam_radius_m=0,alert_range_m=0,charge_start_m=0,leash_m=0,min_chase_duration_s=0,chase_speed_mps=0;
};

// 角色定义标识、身份类别、外观与行为各自独立，控制权切换不改变这些信息。
struct ActorProfile {
    std::string definition_id,innate_ability_id;
    EntityKind role=EntityKind::character;
    uint32_t appearance=NAUTILUS_APPEARANCE_HUMAN;
    uint32_t discovery=0;
    BehaviorProfile behavior;
    double poise=0;
    bool combatant()const noexcept{return behavior.algorithm==AIBehavior::tactical||behavior.algorithm==AIBehavior::pursuit;}
};
}
