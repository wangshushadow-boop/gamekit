#pragma once
#include "local_game.hpp"
#include <algorithm>

namespace nautilus::test {
// 测试能力路由时，目标必须位于观察者真实视野内；不修改产品视野角或 AI 规则。
// 通过正式存档恢复入口设置玩家初始位姿，且必须在模拟和发放初始物品前调用。
inline bool place_player_in_view(LocalGame& game, ActorId observer_id, double distance_m) {
    const auto snapshot=game->snapshot();
    const auto observer=std::find_if(snapshot.actors.begin(),snapshot.actors.end(),
        [observer_id](const auto& actor){return actor.id==observer_id;});
    if(observer==snapshot.actors.end()||!(distance_m>0))return false;
    Pose target{observer->p,observer->f};
    advance(target,distance_m/snapshot.radius);
    if(!in_enemy_view({observer->p,observer->f},target.p))return false;
    auto player=game.capture_player();
    player.p=target.p;
    player.f=toward(target.p,observer->p);
    return game.restore_player_and_planet(player,game->capture_planet(0));
}
}
