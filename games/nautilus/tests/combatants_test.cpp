#include "nautilus/nautilus_game.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    namespace fs=std::filesystem;
    const fs::path root(argv[1]),fixture=root/"combatants_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);fs::copy(root/"templates",fixture/"templates",fs::copy_options::recursive);
    fs::copy_file(root/"world.yaml",fixture/"world.yaml");fs::copy_file(root/"combat.yaml",fixture/"combat.yaml");
    {std::ofstream file(fixture/"templates/combat/actors.yaml");
     file<<"schema_version: 1\nactors:\n"
           "  - {x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword, nautilus_shield], spares: [nautilus_bow]}\n"
           "  - {x_m: 1, z_m: -1, faction: settlers, gear: [nautilus_sword], spares: []}\n";}
    Game game(fixture,42);
    CHECK(game.combat_actor_count()==3);
    std::vector<nautilus_actor_combat_frame> rows(game.combat_actor_count());
    game.read_combat_actors(rows);
    CHECK(rows[0].id==game.snapshot().actors[0].id);
    CHECK(rows[1].id!=rows[2].id&&rows[1].gears[0]==NAUTILUS_GEAR_SWORD+1&&rows[1].gears[1]==NAUTILUS_GEAR_SHIELD+1);
    CHECK(rows[2].gears[0]==NAUTILUS_GEAR_SWORD+1);
    bool action=false;
    for(int i=0;i<200&&!action;++i){
        game.update(20);game.read_combat_actors(rows);
        action=rows[1].stage>0||rows[2].stage>0||rows[1].switch_phase>=0||rows[2].switch_phase>=0;
    }
    CHECK(action); // 真实 Game 调度，而不是只调用独立执行器
    fs::remove_all(fixture);return 0;
}
