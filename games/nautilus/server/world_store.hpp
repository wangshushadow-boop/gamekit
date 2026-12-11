#pragma once
#include "native_connection.hpp"
#include "nautilus/game_host.hpp"

namespace nautilus::lan {
// 锁覆盖从读取到最后一次检查点的整个宿主生命期。
class WorldStore {
public:
    explicit WorldStore(const std::filesystem::path& path);
    std::unique_ptr<GameHost> load(const std::filesystem::path& root);
    void checkpoint(const GameHost& world) const;
private:
    std::filesystem::path path_;
    FileDescriptor lock_;
    std::string config_header_;
};
}
