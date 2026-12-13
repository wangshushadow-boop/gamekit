#pragma once
#include "nautilus/game_host.hpp"
#include <functional>

namespace nautilus::lan {
// 只投影当前玩家可见的有限选项。服务端再次从最新状态生成候选，绝不接受客户端申报收益或归属。
struct Operation {
    std::string group,title,detail;
    std::vector<uint64_t> args;
    bool confirm=false;
    std::function<bool(GameHost&,const InstanceBinding&,uint64_t)> apply;
};
using Operations=std::vector<Operation>;
void party_operations(Operations&,const GameHost&,const InstanceBinding&);
Operations operations(const GameHost&,const InstanceBinding&);
bool execute_operation(GameHost&,const InstanceBinding&,uint64_t serial,const std::vector<uint64_t>& args);
}
