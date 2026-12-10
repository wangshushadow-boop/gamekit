#include "world_store.hpp"
#include <fcntl.h>
#include <sys/file.h>
#include <fstream>

namespace nautilus::lan {
WorldStore::WorldStore(const std::filesystem::path& path)
    : path_(path), lock_(open((path.string() + ".lock").c_str(), O_CREAT | O_RDWR, 0600)) {
    if (lock_.get() < 0 || flock(lock_.get(), LOCK_EX | LOCK_NB) != 0)
        throw std::runtime_error("不能独占世界存档");
}

std::unique_ptr<Universe> WorldStore::load(const std::filesystem::path& root) {
    if (!std::filesystem::exists(path_)) return {};
    std::ifstream in(path_, std::ios::binary);
    if (!in) throw std::runtime_error("无法读取世界存档");
    std::string data{std::istreambuf_iterator<char>(in), {}};
    if (data.starts_with("# nautilus-config ")) {
        const auto newline = data.find('\n');
        if (newline == std::string::npos) throw std::runtime_error("存档配置头不完整");
        config_header_ = data.substr(0, newline + 1);
    }
    auto world = Universe::restore(root, std::string_view(data).substr(config_header_.size()));
    world->resume_guests();
    return world;
}

void WorldStore::checkpoint(const Universe& world) const {
    const auto data = world.save_shared();
    if (data.size() > 8 * 1024 * 1024) throw std::runtime_error("世界进度超出可读取的存档大小");
    const auto tmp = path_.string() + ".server.tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << config_header_ << data;
    out.close();
    if (!out) throw std::runtime_error("无法写入世界存档");
    std::filesystem::rename(tmp, path_);
}
}
