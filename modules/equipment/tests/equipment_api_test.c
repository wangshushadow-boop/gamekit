#include "gamekit/equipment/equipment_api.h"
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int main(int argc,char** argv){
    CHECK(argc==3);
    gear_context* g=gear_create(argv[1]);
    CHECK(g&&gear_load(g,argv[2],"weapon")==GEAR_OK);
    CHECK(!gear_attach(g,9)&&!gear_change(g,9,0,77,"iron_sword",0));
    uint64_t item=0;
    CHECK(!gear_get(g,9,0,&item)&&item==77);
    CHECK(gear_detach(g,9)==GEAR_NOT_EMPTY);
    CHECK(!gear_change(g,9,0,0,0,1)&&!gear_detach(g,9));
    gear_destroy(g);
    return 0;
}
