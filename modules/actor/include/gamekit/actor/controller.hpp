#pragma once
#include "gamekit/actor/types.hpp"

namespace gamekit::actor {
// 玩家和会话必须成对提供。无人控制和 AI 都不占用玩家或会话。
struct ControllerBinding {
    ControllerKind kind=ControllerKind::none;
    uint64_t player_id=0;
    uint64_t session=0;

    constexpr bool valid() const noexcept {
        if(kind==ControllerKind::player)return player_id&&session;
        return (kind==ControllerKind::none||kind==ControllerKind::ai)&&!player_id&&!session;
    }
};
}
