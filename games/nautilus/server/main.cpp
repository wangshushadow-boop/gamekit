#include "poses.hpp"
#include "live_rules.hpp"
#include "jolt_platform.hpp"
#include "server_host.hpp"
#include "world_store.hpp"
#include <csignal>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nautilus;
    try {
        std::signal(SIGTERM, lan::request_stop);
        std::signal(SIGINT, lan::request_stop);
        if (argc >= 2 && std::string_view(argv[1]) == "--jolt-platform") {
            if (argc != 4) throw std::runtime_error("nautilus_server --jolt-platform DATA PORT");
            auto cfg = load_config(std::filesystem::path(argv[2]) / "world.yaml");
            lan::JoltPlatform scene(cfg.radius, cfg.gravity, cfg.jump_speed);
            lan::serve_platform(scene, std::stoi(argv[3]));
            return 0;
        }
        if (argc < 3 || argc > 6) throw std::runtime_error("nautilus_server DATA POSES [IPv4 [PORT [SAVE]]]");
        lan::Poses poses(argv[2]);
        lan::WorldStore store(argc == 6 ? argv[5] : "nautilus-online.yaml");
        auto world = store.load(argv[1]);
        const bool fresh = !world;
        if (fresh) world = std::make_unique<Universe>(argv[1], 42, 1, 22, NAUTILUS_FOREST, true);
        if (world->enable_planet_physics() != NAUTILUS_OK) throw std::runtime_error("星球碰撞初始化失败");
        auto active_rules = std::filesystem::path(argv[1]) / "world.yaml";
        if (const char* rules = std::getenv("NAUTILUS_ACTIVE_RULES"); rules && *rules) {
            active_rules = rules;
            std::ifstream in(rules);
            if (!in) throw std::runtime_error("无法读取当前星球的运行参数");
            std::string yaml{std::istreambuf_iterator<char>(in), {}};
            world->game().apply_tuning(NAUTILUS_TUNING_WORLD, yaml.c_str(), false);
        }
        world->game().set_pose_sampler(lan::Poses::sample, &poses);
        world->game().validate_pose_sampler();
        if (fresh && !world->game().equip_starter_main_hand())
            throw std::runtime_error("无法装备初始主手物品");
        world->game().leave_player(world->game().primary_session());
        lan::LiveRules live(*world, argv[1], active_rules);
        lan::serve_planet(*world, poses, live, store, argc >= 4 ? argv[3] : "127.0.0.1",
                          argc >= 5 ? std::stoi(argv[4]) : 28777);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
