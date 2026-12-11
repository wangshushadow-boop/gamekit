#pragma once
#include "native_connection.hpp"
#include "nautilus/game_host.hpp"
#include <sqlite3.h>

namespace nautilus::lan {
// SQLite WAL 是联机世界唯一持久存储。锁覆盖宿主整个生命周期。
// 角色、场景、位置、事务回执按记录分离；同一次领域提交写入同一数据库事务。
class WorldStore {
public:
    explicit WorldStore(const std::filesystem::path& path);
    std::unique_ptr<GameHost> load(const std::filesystem::path& root);
    void checkpoint(const GameHost& world)const; // 目录/身份/旅行等结构变更
    void checkpoint_active(const GameHost& world)const;
    void commit_asset(const GameHost& world,uint64_t player)const;
    void commit_simulation_assets(const GameHost& world)const;
private:
    void persist(std::string_view encoded,bool full)const;
    FileDescriptor lock_;
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> database_{nullptr,sqlite3_close};
};
}
