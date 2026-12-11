#pragma once
#include "interest.hpp"
#include "native_connection.hpp"
#include "player_session.hpp"

namespace nautilus::lan {
struct PlanetConnection {
    explicit PlanetConnection(FileDescriptor fd) : wire(std::move(fd)) {}
    NativeConnection wire;
    PlayerSession player;
    bool needs_map = true;
    uint64_t collision_revision = 0, rules_sent = 0;
    Interest interest;
    std::vector<nautilus_impact> pending_hits;
    std::string cookie = ticket();
    sockaddr_in datagram_address{};
    Clock::time_point datagram_time{};
    unsigned datagrams = 0;
    bool realtime(Clock::time_point now) const {
        return datagram_time != Clock::time_point{} && now - datagram_time < std::chrono::milliseconds(500);
    }
};
void send_frame(SurfaceScene&, const std::vector<PlanetConnection*>&, Clock::time_point, const LiveRules&, const GameHost&);
void send_motion(SurfaceScene&, const std::vector<PlanetConnection*>&, Clock::time_point);
void read_datagrams(int, GameHost&, std::vector<PlanetConnection>&);
void write_datagrams(int, SurfaceScene&, const std::vector<PlanetConnection*>&, const InterestRules&);
}
