#pragma once
#include "ai_api.h"
#include <cstdint>
#include <string>
#include <vector>
namespace gamekit::ai {
using Rule=ai_rule;using Candidate=ai_candidate;using TargetResult=ai_target_result;
using ActionOption=ai_action_option;using DecisionInput=ai_decision_input;using Intent=ai_intent;
using Vec3=ai_vec3;using SteeringInput=ai_steering_input;using FormationInput=ai_formation_input;using Error=ai_error;
using Behavior=ai_behavior;
struct Definition {
    std::uint32_t schema_version=2;
    std::string id;
    Rule rule{};
    std::vector<Behavior> behaviors;
};
template<class T> struct Result {Error error=AI_OK;T value{};explicit operator bool()const noexcept{return error==AI_OK;}};
}
