#pragma once
#include "native_connection.hpp"
#include "nautilus/game_host.hpp"
#include <sqlite3.h>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>

namespace nautilus::lan {
// SQLite WAL 是联机世界唯一持久存储。锁覆盖宿主整个生命周期。
// 角色、场景、位置、事务回执按记录分离；同一次领域提交写入同一数据库事务。
class WorldStore {
public:
    explicit WorldStore(const std::filesystem::path& path);
    ~WorldStore();
    WorldStore(const WorldStore&)=delete;
    WorldStore& operator=(const WorldStore&)=delete;
    std::unique_ptr<GameHost> load(const std::filesystem::path& root);
    void checkpoint(const GameHost& world,std::vector<uint64_t> affected={})const; // 目录/身份/旅行等结构变更
    void checkpoint_active(const GameHost& world,std::span<const uint64_t> selected={})const;
    void commit_asset(const GameHost& world,uint64_t player)const;
    void commit_simulation_assets(const GameHost& world)const;
    // 只有已完成提交的权威状态可进入网络发布阶段；错误在宿主线程重新抛出。
    bool ready(uint64_t scene)const;
    void wait()const;
    double last_save_ms()const{std::lock_guard lock(mutex_);return save_ms_;}
private:
    struct WriteBatch {std::string encoded;bool full;std::vector<uint64_t> scopes;};
    mutable std::map<uint64_t,size_t> outstanding_;
    void enqueue(std::string encoded,bool full,std::vector<uint64_t> scopes)const;
    // 只由宿主线程维护，标记已排入同一写队列的共同基线。
    mutable uint64_t checkpoint_revision_=0;
    bool needs_checkpoint(const GameHost&)const;
    void write_loop();
    void persist(std::string_view encoded,bool full)const;
    FileDescriptor lock_;
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> database_{nullptr,sqlite3_close};
    mutable std::mutex mutex_;
    mutable std::condition_variable condition_;
    mutable std::deque<WriteBatch> pending_;
    mutable std::exception_ptr failure_;
    bool stopping_=false,writing_=false;
    double save_ms_=0;
    std::thread writer_;
};
}
