#include "gamekit/spatial/cell_grid.hpp"
#include <string_view>
using namespace gamekit::spatial;
struct Map {
    enum class Layer {station};
    static constexpr size_t count=1;
    static constexpr LayerMask default_mask=layer(Layer::station);
    static bool accepts(EntityId,Layer){return true;}
};
std::string_view workload(){return "grid_update_and_query";}
uint64_t run(uint32_t count){
    CellGrid<Map> grid(2);
    uint64_t hits=0;
    for(uint32_t i=0;i<count;++i){
        const Vec3 point{double(i%128),0,double(i/128)};
        grid.put(1+i%4096,Map::Layer::station,point);
        hits+=grid.within(point,2).size();
    }
    return hits;
}
