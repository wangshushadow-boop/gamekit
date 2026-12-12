#include "gamekit/spatial/cell_grid.hpp"
#include <iostream>
using namespace gamekit::spatial;
struct Map {
    enum class Layer {station};
    static constexpr size_t count=1;
    static constexpr LayerMask default_mask=layer(Layer::station);
    static bool accepts(EntityId,Layer){return true;}
};
int main(){
    CellGrid<Map> grid(2);
    grid.put(1,Map::Layer::station,{0,0,0});
    grid.put(2,Map::Layer::station,{4,0,0});
    const auto nearby=grid.within({0,0,0},1);
    std::cout<<"nearby="<<nearby.size()<<'\n';
    return nearby.size()==1&&nearby.front().id==1?0:1;
}
