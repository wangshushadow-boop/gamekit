#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    for(uint32_t style=NAUTILUS_FOREST;style<=NAUTILUS_SNOW;++style){
        Game a(root,42,11,22,style),b(root,42,11,22,style),different(root,43,11,22,style);
        const auto terrain=a.terrain(),same=b.terrain(),other=different.terrain();
        CHECK(terrain.size()==NAUTILUS_TERRAIN_WIDTH*NAUTILUS_TERRAIN_HEIGHT);
        bool changed=false,river=false,water=false,mountain=false;
        for(std::size_t i=0;i<terrain.size();++i){
            CHECK(terrain[i].height_m==same[i].height_m&&terrain[i].surface==same[i].surface);
            CHECK(std::isfinite(terrain[i].height_m));
            changed|=terrain[i].height_m!=other[i].height_m||terrain[i].surface!=other[i].surface;
            river|=terrain[i].surface==NAUTILUS_RIVER;water|=terrain[i].surface==NAUTILUS_WATER;
            mountain|=terrain[i].height_m>0.5;
        }
        CHECK(changed&&river&&water&&mountain);
        CHECK(a.resources().size()==16&&a.planet_state().style==style&&a.planet_state().seed==42);
        for(std::size_t i=0;i<a.resources().size();++i){
            CHECK(valid_unit(a.resources()[i].p));
            CHECK(angular(a.resources()[i].p,b.resources()[i].p)<1e-6);
            CHECK(a.resources()[i].kind==b.resources()[i].kind);
        }
        CHECK(angular(a.resources()[0].p,different.resources()[0].p)>1e-7);
        // 每种星球均可在出生区采集，且记录发现图鉴。
        CHECK(a.submit_input(0,0,0,NAUTILUS_GATHER_WOOD)==0);a.update(20);
        CHECK(a.home_state().wood==1&&(a.planet_state().collection_mask&NAUTILUS_FOUND_WOOD));
        auto v4=a.save_v4();CHECK(v4.base.base.base.version==4&&v4.resource_count==16);
        auto v3=v4.base;v3.base.base.version=3;auto v2=v3.base;v2.base.version=2;auto v1=v2.base;v1.version=1;
        CHECK(b.restore_initial(v1,a.bushes())&&b.restore_shop(v2)&&b.restore_home(v3,a.buildings())&&b.restore_planet(v4));
        CHECK(b.resources()[0].ready==a.resources()[0].ready&&b.planet_state().collection_mask==a.planet_state().collection_mask);
        CHECK(!different.restore_planet(v4));
        v4.extra_resource_ready[0]=-1;CHECK(!b.restore_planet(v4));
    }
    std::cout<<"Planet generation: four styles, repeatability, resources and persistence passed\n";
}
