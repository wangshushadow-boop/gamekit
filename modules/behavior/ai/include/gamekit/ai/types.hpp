#pragma once

#include "ai_api.h"
#include <cstdint>

namespace gamekit::ai {
// C++ 和 C 共用固定宽度的数值布局。
using Error = ai_error;
using Rule = ai_rule;
using Candidate = ai_candidate;
using TargetResult = ai_target_result;
using UtilityTerm = ai_utility_term;
using ActionOption = ai_action_option;
using ScheduleWindow = ai_schedule_window;
using ActionOverride = ai_action_override;
using Behavior = ai_behavior;
using DecisionInput = ai_decision_input;
using Intent = ai_intent;
using Vec3 = ai_vec3;
using SteeringInput = ai_steering_input;
using FormationInput = ai_formation_input;
}
