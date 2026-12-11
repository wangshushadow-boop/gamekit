#pragma once
#include "nautilus/game_host.hpp"
#include <array>

namespace nautilus::lan {
class LiveRules;

// 玩家身份跨连接恢复，session 只在本次加入的活动星球中有效。
struct PlayerSession {
    GameHost::Binding binding{};
    uint64_t epoch = 1;
    bool owner = false;
    int result = 0;
    uint64_t movement_ack = 0, reliable_seq = 0, motion_seq = 0, aim_seq = 0, tuning_ack = 0;
    bool tuning_reply = false;
    bool asset_committed = false, simulation_assets_committed = false;
    uint64_t asset_reply_seq=0;
    int32_t asset_reply_result=0;
    std::string tuning_error;

    bool receive(GameHost& world, const std::array<std::string, 2>& codes,
                 LiveRules& rules, const std::string& line);
    bool dispatch(SurfaceScene& game, const std::string& line, bool datagram);
private:
    uint64_t applied = 0;
};
}
