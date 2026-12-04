#pragma once
#include <string_view>
namespace nautilus {
// 玩法阵营关系；neutral/未知阵营默认不可攻击。同阵营不伤害。
// 野生动物互相中立，玩家与野生动物可交战；预留敌对人形角色 raiders。
inline bool hostile(std::string_view a,std::string_view b) noexcept{
    if(a==b)return false;
    const auto known=[](std::string_view f){return f=="settlers"||f=="wildlife"||f=="raiders";};
    return known(a)&&known(b);
}
}
