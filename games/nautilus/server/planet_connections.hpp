#pragma once
#include "interest.hpp"
#include "native_connection.hpp"
#include "player_session.hpp"

namespace nautilus::lan {
struct StampedActionResult {
    uint64_t tick, actor;
    nautilus_action_result result;
};
struct PlanetConnection {
    explicit PlanetConnection(FileDescriptor fd) : wire(std::move(fd)) {}
    NativeConnection wire;
    PlayerSession player;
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
    std::string cookie = ticket();
    sockaddr_in datagram_address{};
    Clock::time_point datagram_time{};
    unsigned datagrams = 0;
    bool realtime(Clock::time_point now) const {
        return datagram_time != Clock::time_point{} && now - datagram_time < std::chrono::milliseconds(500);
    }
};
void collect_action_feedback(SurfaceScene&, const std::vector<PlanetConnection*>&);
void send_frame(SurfaceScene&, const std::vector<PlanetConnection*>&, Clock::time_point, const LiveRules&, const GameHost&);
void send_motion(SurfaceScene&, const std::vector<PlanetConnection*>&, Clock::time_point);
void read_datagrams(int, GameHost&, std::vector<PlanetConnection>&);
void write_datagrams(int, SurfaceScene&, const std::vector<PlanetConnection*>&, const InterestRules&);
}
