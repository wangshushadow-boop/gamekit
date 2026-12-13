#pragma once

#include "gamekit/vehicle/vehicle.hpp"
#include "nautilus/ecs/components/motion_types.hpp"
#include "nautilus/scene_types.hpp"
#include <functional>
#include <map>

namespace YAML { class Node; }

namespace nautilus::business::expedition::vehicles {

struct VehicleView {
    uint64_t ship,revision;
    InstanceAddress address;
    std::vector<uint64_t> seats,cargo; // 按座号排列的角色编号、随船的 M06 容器编号。
    uint64_t driver()const noexcept{return seats.empty()?0:seats.front();}
    std::vector<uint64_t> crew()const;
    bool operator==(const VehicleView&)const=default;
};

// 宿主按当前角色绑定、准入和舱门距离提供，提交时重新查询。
struct Eligibility {
    InstanceAddress address;
    bool can_board=false,can_drive=false;
    double distance_m=0,reach_m=0;
};

struct OccupancyPlan {
    uint64_t ship,revision,character;
    size_t seat;
};

class Service {
public:
    bool create(uint64_t ship,InstanceAddress address,size_t seat_count,std::vector<uint64_t> cargo={});
    std::optional<VehicleView> view(uint64_t ship)const;
    uint64_t aboard(uint64_t character)const noexcept;
    bool at(InstanceAddress address)const noexcept;
    bool refit(uint64_t ship,size_t seat_count);

    // 同船乘员再次选座表示换座，不允许直接跨船占座。
    std::optional<OccupancyPlan> plan_board(uint64_t ship,size_t seat,uint64_t character,Eligibility eligibility)const;
    bool commit(const OccupancyPlan&,Eligibility current);
    bool leave(uint64_t ship,uint64_t character);
    bool handover(uint64_t ship,uint64_t from,uint64_t to,Eligibility current);
    // 只给出局部米制位移，宿主交 M04 处理碰撞和位姿。
    std::optional<MotionStep> drive(uint64_t ship,uint64_t character,Eligibility current,
        Vec3 direction,double speed_mps,double dt)const;
    // 宿主在整组交接的候选副本上调用，确认船员和货舱都可安置后统一发布。
    bool transfer(const VehicleView& expected,InstanceAddress destination);

    YAML::Node save()const;
    bool restore(const YAML::Node&);
    bool valid_for(const std::function<bool(InstanceAddress)>& valid_address,
        const std::function<bool(uint64_t,InstanceAddress)>& valid_crew)const;

private:
    struct Ship {
        InstanceAddress address;
        gamekit::vehicle::Vehicle seats;
        std::vector<uint64_t> cargo;
        uint64_t revision=1;
    };
    std::map<uint64_t,Ship> ships_;
};

} // namespace nautilus::business::expedition::vehicles
