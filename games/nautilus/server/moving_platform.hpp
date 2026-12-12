#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace nautilus::lan {
// 与正常星球分开运行的服务器物理场景，复用现有双席位连接和固定步。
class MovingPlatform {
public:
    MovingPlatform(double radius,double gravity,double jump_speed);
    ~MovingPlatform();
    uint64_t join_player(int seat);
    void leave_player(uint64_t session);
    void update(unsigned milliseconds);
    std::string snapshot(int seat) const;
    friend bool command(MovingPlatform&,uint64_t,const std::string&,int&);
private:
    struct Scene;
    std::unique_ptr<Scene> scene_;
};
}
