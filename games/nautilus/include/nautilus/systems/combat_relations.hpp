#pragma once
#include "gamekit/faction/faction.hpp"
#include <string_view>

namespace nautilus {

inline const gamekit::faction::FactionRelations& combat_factions(){
    using namespace gamekit::faction;
    // 角色归属由 Character 管理。只有居民与掠夺者互相敌对。
    static const FactionRelations factions({"settlers","raiders","wildlife","neutral"},{
        {"settlers","raiders",Relation::hostile,Direction::both}
    });
    return factions;
}

inline bool hostile(std::string_view source,std::string_view target){
    return combat_factions().relation(source,target)==gamekit::faction::Relation::hostile;
}

inline bool friendly(std::string_view source,std::string_view target){
    return combat_factions().relation(source,target)==gamekit::faction::Relation::friendly;
}

} // namespace nautilus
