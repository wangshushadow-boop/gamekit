#include "local_game.hpp"
#include <cstdlib>
#include <iostream>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    LocalGame game(std::filesystem::path(argv[1]),42);game.grant_starter_items();
    auto revision=game->inventory_revision();
    const auto inventory=game->player_inventory();
    CHECK(game->inventory_revision()==revision);
    CHECK(game->rename_bag(0,"P7")==NAUTILUS_OK&&game->inventory_revision()!=revision);
    revision=game->inventory_revision();
    CHECK(game->rename_bag(0,"P7")==NAUTILUS_OK&&game->inventory_revision()==revision);
    CHECK(game->rename_bag(UINT32_MAX,"bad")!=NAUTILUS_OK&&game->inventory_revision()==revision);
    uint64_t bow=0;
    for(const auto& row:inventory.items)if(std::string_view(row.definition_id)=="nautilus_bow")bow=row.id;
    CHECK(bow&&game->equip_item(bow)==NAUTILUS_OK&&game->inventory_revision()!=revision);
    revision=game->inventory_revision();
    CHECK(game->equip_item(UINT64_MAX)!=NAUTILUS_OK&&game->inventory_revision()==revision);
    return 0;
}
