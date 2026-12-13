#pragma once
#include "nautilus/business/simulation/characters.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus {
class GameHost;
// 宿主独占的跨场景业务。驻留、资产和控制资格始终从当前宿主查询。
class WorldServices {
public:
    explicit WorldServices(GameHost& host):host_(host){}
    WorldServices(const WorldServices&)=delete;
    WorldServices& operator=(const WorldServices&)=delete;
private:
    friend class GameHost;
    YAML::Node save()const;
    bool restore(const YAML::Node& snapshot);
    GameHost& host_;
    business::simulation::characters::Service professions_;
};
}
