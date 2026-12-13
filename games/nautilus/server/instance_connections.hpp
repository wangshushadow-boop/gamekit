#pragma once
#include "interest.hpp"
#include "rtc_transport.hpp"
#include "native_connection.hpp"
#include "player_session.hpp"
#include "scene_frames.hpp"
#include "operations/catalog.hpp"

namespace nautilus::lan {
class LiveRules;
struct StampedActionResult {
    uint64_t tick, actor;
    nautilus_action_result result;
};
struct InstanceConnection {
    explicit InstanceConnection(std::shared_ptr<rtc::WebSocket> socket):rtc(std::move(socket)){}
    RtcWire rtc;
    Clock::time_point last=Clock::now();
    SceneFrames frames;
    PlayerSession player;
    // 最多暂存一条等待目标场景或全局调参的命令，可靠通道后续包留在传输层。
    std::vector<uint8_t> deferred_command;
    Clock::time_point travel_deadline{};
    bool needs_map = true;
    uint64_t collision_revision = 0, rules_sent = 0;
    uint64_t next_operations_tick=0, directory_revision=0;
    Operations pending_menu,last_menu;
    std::vector<std::array<uint64_t,5>> pending_sites;
    Interest interest;
    std::vector<nautilus_impact> pending_hits;
    std::vector<StampedActionResult> pending_actions;
    uint64_t feedback_actor=0, feedback_tick=0;
    uint32_t feedback_dropped=0;
    void reset_action_feedback(){
        pending_actions.clear();feedback_actor=feedback_tick=0;feedback_dropped=0;
    }
    void reset_after_travel(){
        needs_map=true;interest={};pending_hits.clear();reset_action_feedback();rules_sent=0;next_operations_tick=0;
        pending_menu.clear();last_menu.clear();
        frames.travel();
    }

};
void publish_instance(GameHost&,uint64_t,const std::vector<InstanceConnection*>&,const LiveRules&,bool);
}
