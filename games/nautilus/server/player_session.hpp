#pragma once
#include "nautilus/game_host.hpp"
#include "wire.hpp"

namespace nautilus::lan {

// 玩家身份跨连接恢复，session 只在本次加入的活动实例中有效。
struct PlayerSession {
    GameHost::Binding binding{};
    uint64_t epoch = 1;
    bool owner = false;
    int result = 0;
    uint64_t reliable_seq = 0;
    bool asset_committed = false, simulation_assets_committed = false;
    // 拒绝过期请求时不消耗持久序号。连接内还需按命令号区分下一次尝试。
    struct AssetReply {uint64_t serial=0,command=0;int32_t result=0;} asset_reply;

    static bool waiting_for_spawn(const GameHost& world,const std::string& credential);
    bool join(GameHost& world,bool host,const std::string& credential);
    void rebind(const GameHost::Binding& next){
        if(binding.address!=next.address){++epoch;applied=motion_seq=aim_received=0;}
        binding=next;
    }
    std::optional<InstanceAddress> travel_target(const GameHost&,const net::Command&)const;
    bool receive(GameHost& world,const net::Command& cmd,bool fast);
private:
    // 接收水位仅用于去重，不能用作执行回执。
    uint64_t applied=0,motion_seq=0,aim_received=0;
};
}
