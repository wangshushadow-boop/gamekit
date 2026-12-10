#pragma once
#include "native_connection.hpp"
#include "nautilus/universe.hpp"

namespace nautilus::lan {
// 锁覆盖从读取到最后一次检查点的整个宿主生命期。
class WorldStore {
public:
    explicit WorldStore(const std::filesystem::path& path);
    std::unique_ptr<Universe> load(const std::filesystem::path& root);
    void checkpoint(const Universe& world) const;
private:
    std::filesystem::path path_;
    FileDescriptor lock_;
    std::string config_header_;
};
}
