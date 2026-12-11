#include "world_store.hpp"
#include <fcntl.h>
#include <sys/file.h>
#include <fstream>
#include <cerrno>
#include <unistd.h>

namespace nautilus::lan {
WorldStore::WorldStore(const std::filesystem::path& path)
    : path_(path), lock_(open((path.string() + ".lock").c_str(), O_CREAT | O_RDWR, 0600)) {
    if (lock_.get() < 0 || flock(lock_.get(), LOCK_EX | LOCK_NB) != 0)
        throw std::runtime_error("不能独占世界存档");
}

std::unique_ptr<GameHost> WorldStore::load(const std::filesystem::path& root) {
    if (!std::filesystem::exists(path_)) return {};
    std::ifstream in(path_, std::ios::binary);
    if (!in) throw std::runtime_error("无法读取世界存档");
    std::string data{std::istreambuf_iterator<char>(in), {}};
    if (data.starts_with("# nautilus-config ")) {
        const auto newline = data.find('\n');
        if (newline == std::string::npos) throw std::runtime_error("存档配置头不完整");
        config_header_ = data.substr(0, newline + 1);
    }
    return GameHost::restore(root, std::string_view(data).substr(config_header_.size()),false);
}

void WorldStore::checkpoint(const GameHost& world) const {
    const auto data = world.save();
    if (data.size() > 8 * 1024 * 1024) throw std::runtime_error("世界进度超出可读取的存档大小");
    const auto tmp = path_.string() + ".server.tmp";
    // 世界、背包、设施及请求回执作为同一文件提交。先同步文件，再原子替换并同步目录。
    const auto bytes=config_header_+data;
    {
        FileDescriptor fd(open(tmp.c_str(),O_CREAT|O_WRONLY|O_TRUNC|O_CLOEXEC,0600));
        if(fd.get()<0)throw std::runtime_error("无法打开世界存档临时文件");
        size_t offset=0;
        while(offset<bytes.size()){
            const auto n=write(fd.get(),bytes.data()+offset,bytes.size()-offset);
            if(n<0&&errno==EINTR)continue;
            if(n<=0)throw std::runtime_error("无法写入世界存档");
            offset+=static_cast<size_t>(n);
        }
        if(fsync(fd.get())!=0)throw std::runtime_error("无法同步世界存档");
    }
    std::filesystem::rename(tmp,path_);
    const auto parent=path_.parent_path().empty()?std::filesystem::path("."):path_.parent_path();
    FileDescriptor dir(open(parent.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC));
    if(dir.get()<0||fsync(dir.get())!=0)throw std::runtime_error("无法同步世界存档目录");
}
}
