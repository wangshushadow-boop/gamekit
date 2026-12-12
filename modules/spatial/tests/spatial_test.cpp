#include "gamekit/spatial/cell_grid.hpp"
#include <cstdlib>
using namespace gamekit::spatial;
enum class Group {store,route};
struct Layers {
    using Layer=Group;
    static constexpr size_t count=2;
    static constexpr LayerMask default_mask=layer(Group::store);
    static bool accepts(EntityId id,Group) { return id<100; }
};
int main(){
    CellGrid<Layers> grid(1);
    grid.put(7,Group::store,{-1,0,0},3);
    grid.put(9,Group::route,{0,0,0});
    if(grid.within({},1).size()!=1||grid.slot(7,Group::store)!=3)return 1;
    grid.put(7,Group::store,{8,0,0});
    grid.configure(3,false);
    if(!grid.within({},1).empty()||grid.ids_within({},1,Group::route)!=std::vector<EntityId>{9})return 2;
    try{grid.put(100,Group::store,{});return 3;}catch(const std::invalid_argument&){}
    if(!grid.erase(9)||grid.erase(9))return 4;
    CellGrid<Layers> sphere(2,10);
    sphere.put(1,Group::store,{0,1,0});
    if(!sphere.within({1,0,0},15).empty()||sphere.within({1,0,0},16).size()!=1)return 5;
}
