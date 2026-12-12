#pragma once
#include "nautilus/ecs/components/actor_runtime.hpp"
namespace nautilus {
// 输入翻译与队列容量约束，不执行伤害、移动或装备事务。
class ActorInputController {
public:
    static nautilus_error submit(ActorRuntime& actor,int32_t walk,int32_t steer,uint32_t flags,uint32_t action,ActorId target);
    static nautilus_error submit_motion(ActorRuntime&,Vec3 movement,Vec3 facing,uint32_t flags,uint32_t action,
                                        ActorId target=0,bool update_continuous=true);
    static void set_motion(ActorRuntime& actor,Vec3 movement,Vec3 facing,uint32_t action);
};
using PlayerController=ActorInputController; // 玩家与 AI 共享输入校验及队列；身份在调用方
}
