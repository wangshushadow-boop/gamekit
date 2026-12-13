#include "../world_store.hpp"
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <stdexcept>

// 只操作管理工具提供的临时库，新建与恢复沿用权威宿主的装配和存档校验。
int main(int argc, char** argv) {
    using namespace nautilus;
    try {
        if (argc != 4) throw std::invalid_argument("nautilus_world_tool create|validate DATA SAVE");
        const std::string_view action(argv[1]);
        if (action == "create") {
            const int fd = open(argv[3], O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
            if (fd < 0) throw std::runtime_error("无法独占新世界临时文件");
            close(fd);
            GameHost world(argv[2]);
            world.bootstrap_world(42, 22, 0);
            lan::WorldStore store(argv[3]);
            store.checkpoint(world);
            store.wait();
        } else if (action != "validate" || !std::filesystem::is_regular_file(argv[3])) {
            throw std::invalid_argument("请指定已有的候选世界数据库");
        }
        lan::WorldStore candidate(argv[3]);
        if (!candidate.load(argv[2])) throw std::runtime_error("世界存档为空");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
