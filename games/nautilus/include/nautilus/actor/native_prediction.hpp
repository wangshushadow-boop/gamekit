#pragma once
#include "nautilus/actor/actor_simulation.hpp"
namespace nautilus {
class Game;
// 本机预测只借用只读定义；场景和 ActorRuntime 均独立。测试与 C ABI 调用同一恢复入口。
nautilus_error restore_actor_prediction(nautilus_motion_scene*,const Game&,std::string_view);
}
