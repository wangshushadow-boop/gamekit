#pragma once
#include "nautilus/universe.hpp"
#include <array>

namespace nautilus::lan {
class LiveRules;

// 玩家身份跨连接恢复，session 只在本次加入的活动星球中有效。
struct PlayerSession {
    uint64_t player_id = 0, session = 0;
    bool owner = false;
    int result = 0;
    uint64_t movement_ack = 0, reliable_seq = 0, motion_seq = 0, aim_seq = 0, tuning_ack = 0;
    bool tuning_reply = false;
    std::string tuning_error;

    bool receive(Universe& world, const std::array<std::string, 2>& codes,
                 LiveRules& rules, const std::string& line);
    bool dispatch(Game& game, const std::string& line, bool datagram);
    bool bind(Game& game);
    void leave(Game& game);
private:
    uint64_t applied = 0;
};
}
