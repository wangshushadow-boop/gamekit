#pragma once

#include "nautilus/business/simulation/world_directory.hpp"
#include <functional>
#include <vector>

namespace YAML { class Node; }
namespace nautilus::business::community::property { class Service; }
namespace nautilus::business::industry::supply_networks { class Service; }

namespace nautilus::business::industry::planetary_engineering {

struct Request {
    uint64_t owner,planet,engine,target; // target 为零时只迁移，合并保留 planet 的身份。
    PlanetPlacement destination;
    bool operator==(const Request&)const=default;
};

struct Relocation {
    enum class Kind:uint32_t { home,instance,character,ship,building,inventory,production,contract,reward,quest,route };
    Kind kind;
    uint64_t id,from,to,revision; // 资产种类与编号唯一，from、to 均为星球编号。
    bool operator==(const Relocation&)const=default;
};

struct Encounter {
    uint64_t planet; // 零表示星系中心的黑洞。
    double progress; // 直线轨迹上首次相遇的里程比例，范围 [0,1]。
    bool operator==(const Encounter&)const=default;
};

struct ProjectView {
    uint64_t id=0,directory_revision=0,period=0;
    Request request{};
    PlanetPlacement origin;
    int64_t spent=0,energy=0;
    bool paused=false,complete=false;
    std::vector<Relocation> relocations;
    bool operator==(const ProjectView&)const=default;
};

class Service {
public:
    // 同星系静止天体。预览包括会阻挡工程的相遇，启动和推进都重新校验。
    std::vector<Encounter> encounters(const WorldDirectory&,const Request&)const;
    std::optional<ProjectView> preview(const WorldDirectory&,const community::property::Service&,
        Request,uint64_t now_tick,const std::vector<Relocation>& relocations)const;
    std::optional<ProjectView> start(const WorldDirectory&,const community::property::Service&,
        Request,uint64_t now_tick,const std::vector<Relocation>& relocations={});
    std::optional<ProjectView> view(uint64_t id)const;
    std::optional<ProjectView> active(uint64_t planet)const;
    bool pause(uint64_t id,uint64_t owner,bool paused);
    bool cancel(uint64_t id,uint64_t owner);
    // 宿主在候选副本调用，核销本期 spent 增量，抵达时与目录和安置结果一起发布。
    std::optional<ProjectView> advance(uint64_t id,const WorldDirectory&,const community::property::Service&,
        const supply_networks::Service&,uint64_t now_tick,const std::vector<Relocation>& relocations={});
    bool references_planet(uint64_t planet)const;
    bool references_engine(uint64_t engine)const;
    bool valid_for(const WorldDirectory&,const std::function<bool(const Request&)>& valid_engine={})const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    bool clear_path(const WorldDirectory&,const Request&)const;
    std::map<uint64_t,ProjectView> projects_;
    uint64_t next_id_=1;
};

} // namespace nautilus::business::industry::planetary_engineering
