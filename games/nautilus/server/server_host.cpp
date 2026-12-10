#include "server_host.hpp"
#include "server_loop.hpp"
#include "planet_connections.hpp"
#include "live_rules.hpp"
#include "world_store.hpp"
#include "poses.hpp"

namespace nautilus::lan {
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void request_stop(int) { stopping = 1; }

void serve_planet(Universe& world, Poses& poses, LiveRules& rules, const WorldStore& store,
                  const char* ip, int port) {
    NativeListener listener(ip, port, true);
    const auto codes = issue_tickets();
    std::vector<PlanetConnection> clients;
    auto planet = world.state().current_planet_id;
    auto checkpoint = Clock::now() + 3s;
    bool dirty = false, motion_only = false;

    auto poll = [&] {
        auto& game = world.game();
        const auto current = world.state().current_planet_id;
        if (current != planet) {
            // 会话号和 AOI 只在一个 Game 内有效。保留连接身份，按玩家 ID 重新加入。
            game.set_pose_sampler(Poses::sample, &poses);
            game.validate_pose_sampler();
            game.leave_player(game.primary_session());
            std::erase_if(clients, [&](auto& c) {
                if (!c.player.session) return false;
                c.needs_map = true;
                c.interest = {};
                c.pending_hits.clear();
                c.datagram_time = {};
                c.cookie = ticket();
                c.rules_sent = 0;
                return !c.player.bind(game);
            });
            planet = current;
            dirty = true;
        }
        auto fd = listener.accept_client();
        if (fd.get() >= 0) clients.emplace_back(std::move(fd));
        std::erase_if(clients, [&](auto& c) {
            auto handle = [&](const std::string& line) {
                return c.player.receive(world, codes, rules, line);
            };
            auto line_limit = [&](std::string_view line) -> size_t {
                return c.player.owner && line.starts_with("T ") ? 197000 : 256;
            };
            const bool keep = c.wire.poll(line_limit, handle) && c.wire.flush();
            if (c.player.session) {
                dirty = true;
                if (!keep) {
                    c.player.leave(world.game());
                    checkpoint = Clock::now();
                }
            }
            return !keep;
        });
        read_datagrams(listener.udp(), world.game(), clients);
    };
    auto step = [&](Clock::time_point now) {
        world.update(20);
        auto& game = world.game();
        write_datagrams(listener.udp(), game, clients, rules.interest);
        for (auto& c : clients) { c.wire.requests = 0; c.datagrams = 0; }
        motion_only = !motion_only;
        if (motion_only) send_motion(game, clients, now);
        else send_frame(game, clients, now, rules);
    };
    run_loop(poll, step, [&](Clock::time_point now) {
        if (!dirty || now < checkpoint) return;
        try { store.checkpoint(world); dirty = false; }
        catch (const std::exception& e) { std::cerr << e.what() << '\n'; }
        checkpoint = now + 3s;
    });
    if (dirty) store.checkpoint(world);
}
}
