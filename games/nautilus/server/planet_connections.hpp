#pragma once
#include "interest.hpp"
#include "rtc_transport.hpp"
#include "native_connection.hpp"
#include "player_session.hpp"
#include "scene_frames.hpp"

namespace nautilus::lan {
struct StampedActionResult {
    uint64_t tick, actor;
    nautilus_action_result result;
};
struct PlanetConnection {
    explicit PlanetConnection(std::shared_ptr<rtc::WebSocket> socket):rtc(std::move(socket)){}
    RtcWire rtc;
    Clock::time_point last=Clock::now();
    SceneFrames frames;
    PlayerSession player;
    // 最多暂存一条等待目标场景或全局调参的命令，可靠通道后续包留在传输层。
    std::vector<uint8_t> deferred_command;
    Clock::time_point travel_deadline{};
    bool needs_map = true;
    uint64_t collision_revision = 0, rules_sent = 0;
    Interest interest;
    std::vector<nautilus_impact> pending_hits;
    std::vector<StampedActionResult> pending_actions;
    uint64_t feedback_actor=0, feedback_tick=0;
    uint32_t feedback_dropped=0;
    void reset_action_feedback(){
        pending_actions.clear();feedback_actor=feedback_tick=0;feedback_dropped=0;
    }

};
void collect_action_feedback(SurfaceScene&, const std::vector<PlanetConnection*>&);
void send_frame(SurfaceScene&, const std::vector<PlanetConnection*>&, const LiveRules&, const GameHost&);
void send_positions(SurfaceScene&, const std::vector<PlanetConnection*>&, const InterestRules&);
}
