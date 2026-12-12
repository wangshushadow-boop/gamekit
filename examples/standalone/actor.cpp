#include "gamekit/actor/registry.hpp"
#include <string_view>
using namespace gamekit::actor;
std::string_view workload(){return "register_and_lookup";}
uint64_t run(uint32_t count){
    Registry<> units;
    for(uint32_t i=1;i<=count;++i)units.append(Runtime{i});
    uint64_t sum=0;
    for(uint32_t i=count;i>0;--i)sum+=units.index_of(i).value();
    return sum;
}
