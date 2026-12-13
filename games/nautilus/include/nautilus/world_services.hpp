#pragma once
#include "nautilus/business/simulation/characters.hpp"
#include "nautilus/business/community/social.hpp"
#include "nautilus/scene_message.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus {
class GameHost;
// 宿主独占的跨场景业务。驻留、资产和控制资格始终从当前宿主查询。
class WorldServices {
public:
    explicit WorldServices(GameHost& host):host_(host){}
    WorldServices(const WorldServices&)=delete;
    WorldServices& operator=(const WorldServices&)=delete;
    using Membership=business::community::social::MembershipView;
    std::optional<Membership> membership(uint64_t player)const;
    enum class Contact {request,accept,decline,remove,block,unblock};
    bool contact(const InstanceBinding&,uint64_t target,Contact action);
    bool create_party(const InstanceBinding& leader);
    bool invite_member(const InstanceBinding& leader,uint64_t target);
    bool join_party(const InstanceBinding& member,uint64_t party);
    bool leave_party(const InstanceBinding& member);
    std::optional<std::vector<InstanceBinding>> travel_party(const InstanceBinding& leader,
        uint64_t membership_revision,InstanceAddress destination);
private:
    friend class GameHost;
    YAML::Node save()const;
    bool restore(const YAML::Node& snapshot);
    GameHost& host_;
    business::community::social::Service social_;
    business::simulation::characters::Service professions_;
};
}
