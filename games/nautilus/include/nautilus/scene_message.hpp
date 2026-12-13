#pragma once
#include "nautilus/scene_types.hpp"
#include <string>

namespace nautilus {
// 场景休眠后本地会话号可以重用。每次取得控制或完成迁移都签发新代次。
struct InstanceBinding {
    InstanceAddress address;
    uint64_t session=0,player_id=0,character_id=0,generation=0;
    bool operator==(const InstanceBinding&)const=default;
};

namespace input {
struct Move {Vec3 movement,facing;uint32_t flags,action;uint64_t target,serial;bool continuous;};
struct Aim {Vec3 camera,direction;uint64_t serial;};
struct Cancel {uint64_t serial;bool continuous;};
struct Switch {uint64_t item;};
struct RenameBag {uint32_t bag;std::string name;};
using Command=std::variant<Move,Aim,Cancel,Switch,RenameBag>;
}
int32_t validate_cartesian_move(SceneKind kind,const input::Move& move) noexcept;
namespace asset {
struct Action {uint32_t action;};
struct Bind {uint32_t slot;uint64_t item;};
struct Swap {uint32_t first,second;};
struct Equip {uint64_t item;uint32_t slot;};
struct Unequip {uint32_t slot;int32_t bag;uint32_t cell;};
struct Move {uint64_t item;uint32_t bag,cell;};
struct Upgrade {uint64_t building,revision;};
struct Access {uint64_t building;uint32_t scope;uint64_t revision;};
struct Grant {uint64_t building,member;uint32_t rights;uint64_t revision;};
struct Facility {uint64_t building;uint32_t operation;uint64_t item;uint32_t count;};
struct Build {uint32_t kind,scope;};
struct Craft {uint32_t kind;};
struct Remove {uint64_t building;};
using Command=std::variant<Action,Bind,Swap,Equip,Unequip,Move,Upgrade,Access,Grant,Facility,Build,Craft,Remove>;
struct Organization {uint32_t operation;uint64_t target;uint32_t rights;};
using Request=std::variant<Command,Organization>;
}
// 消息拥有全部参数，不保留网络缓冲、连接、其他场景或可写世界状态的引用。
struct SceneMessage {
    InstanceBinding binding;
    uint64_t sequence;
    std::variant<input::Command,asset::Command> body;
};
}
