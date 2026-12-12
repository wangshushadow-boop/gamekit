#pragma once
#include <functional>
#include <map>
#include <string>

namespace gamekit::character {
struct ResourceRule {
    std::string capacity;
    bool vital=false;
    bool operator==(const ResourceRule&) const=default;
};
using ResourceRules=std::map<std::string,ResourceRule,std::less<>>;

struct ResourceChange {
    float current=0;
    bool died=false; // 本次操作是否首次耗尽生命型资源
};
}
