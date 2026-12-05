#pragma once
#include <string_view>
namespace nautilus {
// 玩法阵营关系；neutral/未知阵营默认不可攻击。同阵营不伤害。
// 野生动物保持中立，只有居民与掠夺者互为敌人。
inline bool hostile(std::string_view a,std::string_view b) noexcept{
    return (a=="settlers"&&b=="raiders")||(a=="raiders"&&b=="settlers");
}
}
