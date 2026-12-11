#include "server_host.hpp"
#include "server_loop.hpp"
#include "planet_connections.hpp"
#include "live_rules.hpp"
#include "world_store.hpp"

namespace nautilus::lan {
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void request_stop(int) { stopping = 1; }

void serve_universe(GameHost& world, LiveRules& rules, const WorldStore& store,
                  const char* ip, int port) {
    NativeListener listener(ip, port, true);
    const auto codes = issue_tickets();
    std::vector<PlanetConnection> clients;
    auto checkpoint = Clock::now() + 3s;
    bool dirty = false, motion_only = false;

    auto poll = [&] {
        auto fd = listener.accept_client();
        if (fd.get() >= 0) clients.emplace_back(std::move(fd));
        std::erase_if(clients, [&](auto& c) {
            auto handle = [&](const std::string& line) {
                const auto before=c.player.epoch;
                if(!c.player.binding.session&&line.starts_with("JOIN1 "))dirty=true;
                const auto ok=c.player.receive(world,codes,rules,line);
                if(c.player.epoch!=before){
                    c.needs_map=true;c.interest={};c.pending_hits.clear();c.reset_action_feedback();c.rules_sent=0;
                    c.datagram_time={};
                }
                return ok;
            };
            auto line_limit = [&](std::string_view line) -> size_t {
                if (!c.player.owner) return 256;
                for (int field = 0; field < 3; ++field) {
                    const auto space = line.find(' ');
                    if (space == std::string_view::npos || space > 20) return 256;
                    line.remove_prefix(space + 1);
                }
                return line.starts_with("T ") ? 197100 : 256;
            };
            const bool keep = c.wire.poll(line_limit, handle) && c.wire.flush();
            if (c.player.binding.session) {
                dirty = true;
                if (!keep) {
                    world.disconnect_player(c.player.binding.player_id);
                    checkpoint = Clock::now();
                }
            }
            return !keep;
        });
        read_datagrams(listener.udp(), world, clients);
    };
    auto step = [&](Clock::time_point now) {
        dirty=world.step_host()||dirty;
        motion_only=!motion_only;
        // 场景绑定与角色实例标识独立；AOI 仍按场景隔离。
        std::map<uint64_t,std::vector<PlanetConnection*>> groups;
        for(auto& c:clients){
            c.wire.requests=0;c.datagrams=0;
            if(c.player.binding.session)groups[c.player.binding.address.scene_id].push_back(&c);
        }
        for(auto& [id,players]:groups){
            auto& game=world.surface_scene(id);
            collect_action_feedback(game,players);
            write_datagrams(listener.udp(),game,players,rules.interest);
            if(motion_only)send_motion(game,players,now);
            else send_frame(game,players,now,rules,world);
        }
    };
    run_loop(poll, step, [&](Clock::time_point now) {
        if (!dirty || now < checkpoint) return;
        try { store.checkpoint(world); dirty = false; }
        catch (const std::exception& e) { std::cerr << e.what() << '\n'; }
        checkpoint = now + 3s;
    });
    store.checkpoint(world);
}
}
