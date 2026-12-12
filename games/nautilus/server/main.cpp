#include "poses.hpp"
#include "live_rules.hpp"
#include "moving_platform.hpp"
#include "server_host.hpp"
#include "world_store.hpp"
#include <csignal>
#include <charconv>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nautilus;
    try {
        std::signal(SIGTERM, lan::request_stop);
        std::signal(SIGINT, lan::request_stop);
        if (argc >= 2 && std::string_view(argv[1]) == "--jolt-platform") {
            if (argc != 4) throw std::runtime_error("nautilus_server --jolt-platform DATA PORT");
            auto cfg = load_config(std::filesystem::path(argv[2]) / "world.yaml");
            lan::MovingPlatform scene(cfg.radius, cfg.gravity, cfg.jump_speed);
            lan::serve_platform(scene, std::stoi(argv[3]));
            return 0;
        }
        if (argc < 3 || argc > 6) throw std::runtime_error("nautilus_server DATA POSES [IPv4 [PORT [SAVE]]]");
        lan::Poses poses(argv[2]);
        lan::WorldStore store(argc == 6 ? argv[5] : "nautilus-online.sqlite3");
        auto world = store.load(argv[1]);
        const bool fresh = !world;
        if(fresh){
            world=std::make_unique<GameHost>(argv[1]);
            world->bootstrap_world(42,22,NAUTILUS_FOREST);
        }
        if (world->enable_native_physics() != NAUTILUS_OK) throw std::runtime_error("星球碰撞初始化失败");
        auto active_rules = std::filesystem::path(argv[1]) / "world.yaml";
        const char* override_path = std::getenv("NAUTILUS_ACTIVE_RULES");
        if (override_path && *override_path) active_rules = override_path;

        lan::LiveRules live(*world, argv[1], active_rules);
        if (override_path && *override_path) world->apply_rules(live.data_root(),"world.yaml",false);
        unsigned workers=0;
        if(const char* setting=std::getenv("NAUTILUS_SCENE_WORKERS")){
            const auto end=setting+std::char_traits<char>::length(setting);
            const auto [pos,error]=std::from_chars(setting,end,workers);
            if(error!=std::errc{}||pos!=end||workers>64)
                throw std::runtime_error("NAUTILUS_SCENE_WORKERS 应为 0 到 64 的整数");
        }
        world->start_host(live.data_root(),lan::Poses::sample,&poses,workers);
        store.checkpoint(*world);store.wait();
        lan::serve_universe(*world, live, store, argc >= 4 ? argv[3] : "127.0.0.1",
                          argc >= 5 ? std::stoi(argv[4]) : 28777);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
