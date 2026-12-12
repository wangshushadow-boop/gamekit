#include "nautilus/core/timing.hpp"
#include "moving_platform.hpp"
#include "server_host.hpp"
#include "server_loop.hpp"
#include <vector>

namespace nautilus::lan {
void serve_platform(MovingPlatform& scene, int port) {
    NativeListener listener("127.0.0.1", port);
    const auto codes = issue_tickets();
    struct Client {
        NativeConnection wire;
        int seat = 0, result = 0;
        uint64_t session = 0;
    };
    std::vector<Client> clients;
    unsigned frame = 0;
    auto poll = [&] {
        auto fd = listener.accept_client();
        if (fd.get() >= 0) clients.push_back({NativeConnection(std::move(fd))});
        std::erase_if(clients, [&](Client& c) {
            auto handle = [&](const std::string& line) {
                if (c.session) return command(scene, c.session, line, c.result);
                for (int i = 0; i < 2; ++i) {
                    if (line == "JOIN1 " + codes[i]) {
                        c.seat = i + 1;
                        c.session = scene.join_player(c.seat);
                        break;
                    }
                }
                return c.session != 0;
            };
            if (c.wire.poll([](std::string_view) { return 256; }, handle) && c.wire.flush()) return false;
            if (c.session) scene.leave_player(c.session);
            return true;
        });
    };
    run_loop(poll, [&](Clock::time_point now) {
        scene.update(simulation_step_ms);
        frame = (frame + 1) % 3;
        for (auto& c : clients) {
            c.wire.requests = 0;
            if (!frame && c.session && c.wire.output.empty()) {
                c.wire.output = scene.snapshot(c.seat);
                c.wire.sent = now;
            }
        }
    });
}
}
