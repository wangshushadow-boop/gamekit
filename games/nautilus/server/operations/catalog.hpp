#pragma once
#include "nautilus/game_host.hpp"
#include <functional>

namespace nautilus::lan {
// 只投影当前玩家可见的有限选项。服务端再次从最新状态生成候选，绝不接受客户端申报收益或归属。
struct PlotPreview {
    uint32_t region;
    std::vector<uint32_t> cells;
    std::optional<uint32_t> entrance;
    bool operator==(const PlotPreview&)const=default;
};
struct Operation {
    std::string group,title,detail;
    std::vector<uint64_t> args;
    bool confirm=false;
    std::function<bool(GameHost&,const InstanceBinding&,uint64_t)> apply;
    std::optional<Vec3> waypoint={}; // 本实例局部米制坐标，仅用于引导
    std::optional<PlotPreview> plot={};
};
using Operations=std::vector<Operation>;
void party_operations(Operations&,const GameHost&,const InstanceBinding&);
void city_operations(Operations&,const GameHost&,const InstanceBinding&);
void voyage_operations(Operations&,const GameHost&,const InstanceBinding&);
void dungeon_operations(Operations&,const GameHost&,const InstanceBinding&);
void boss_operations(Operations&,const GameHost&,const InstanceBinding&);
void estate_operations(Operations&,const GameHost&,const InstanceBinding&);
void site_operations(Operations&,const GameHost&,const InstanceBinding&);
void industry_operations(Operations&,const GameHost&,const InstanceBinding&);
void market_operations(Operations&,const GameHost&,const InstanceBinding&);
void research_operations(Operations&,const GameHost&,const InstanceBinding&);
void care_operations(Operations&,const GameHost&,const InstanceBinding&);
void engineering_operations(Operations&,const GameHost&,const InstanceBinding&);
void conflict_operations(Operations&,const GameHost&,const InstanceBinding&);
void invasion_operations(Operations&,const GameHost&,const InstanceBinding&);
Operations operations(const GameHost&,const InstanceBinding&);
bool execute_operation(GameHost&,const InstanceBinding&,uint64_t serial,const std::vector<uint64_t>& args);
}
