#pragma once
#include "nautilus/game_host.hpp"
#include "wire.hpp"

namespace nautilus::lan {
class LiveRules;

// 玩家身份跨连接恢复，session 只在本次加入的活动实例中有效。
struct PlayerSession {
    GameHost::Binding binding{};
    uint64_t epoch = 1;
    bool owner = false;
    int result = 0;
    uint64_t reliable_seq = 0, tuning_ack = 0;
    bool tuning_reply = false;
    bool asset_committed = false, simulation_assets_committed = false;
    uint64_t asset_reply_seq=0;
    int32_t asset_reply_result=0;
    std::string tuning_error;

    static bool waiting_for_spawn(const GameHost& world,const std::string& credential);
    bool join(GameHost& world,bool host,const std::string& credential);
    std::optional<InstanceAddress> travel_target(const GameHost&,const net::Command&)const;
    bool receive(GameHost& world,LiveRules& rules,const net::Command& cmd,bool fast);
private:
    // 接收水位仅用于去重，不能用作执行回执。
    uint64_t applied=0,motion_seq=0,aim_received=0;
};
}
