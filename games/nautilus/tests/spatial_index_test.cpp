#include "nautilus/spatial/spatial_hash.hpp"
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace {
std::set<EntityId> ids(const std::vector<CellEntry>& rows){
    std::set<EntityId> result;
    for(const auto& row:rows)CHECK(result.insert(row.id).second);
    return result;
}
void compare(double radius){
    CellGrid grid(4,radius);
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> random(-100,100);
    auto position=[&]{
        const Vec3 p{random(rng),random(rng),random(rng)};
        return radius?scale(p,1/std::sqrt(dot(p,p))):p;
    };
    std::vector<Vec3> points;
    for(size_t i=0;i<2000;++i){
        points.push_back(position());
        grid.put(i+1,Layer::actor,points.back(),i);
    }
    // 每轮跨多格搬移，对比全量距离真值，同时检查稳定顺序、无遗漏和无重复。
    for(unsigned step=0;step<160;++step){
        if(step==60)grid.configure(.25,true);
        if(step==110)grid.configure(9,false);
        const auto index=rng()%points.size();
        points[index]=position();grid.put(index+1,Layer::actor,points[index],index);
        const auto p=position();
        const auto range=step*1.5;
        const auto hits=grid.within(p,range);
        size_t j=0;
        for(size_t i=0;i<points.size();++i){
            const auto delta=sub(points[i],p);
            const double distance=radius?angular(points[i],p)*radius:std::sqrt(dot(delta,delta));
            if(distance<=range){
                CHECK(j<hits.size()&&hits[j].id==i+1&&hits[j].slot==i);
                ++j;
            }
        }
        CHECK(j==hits.size());
    }
    CHECK(ids(grid.within(points.front(),1e15)).size()==points.size());
    grid.clear(Layer::actor);CHECK(!grid.occupied_cells());
}
}
int main(){
    compare(0);compare(64);
    CellGrid grid(4),other(4);
    const EntityId id=(1ULL<<53)-1;
    const Vec3 start{-4.01,-4,0};
    grid.put(id,Layer::actor,start);
    CHECK(grid.find(id)->cell==(Cell{-2,-1,0}));
    CHECK(grid.within({-4,-4,0},.02).size()==1);
    grid.put(id,Layer::actor,{1,2,3});
    grid.put(id,Layer::actor,{2,2,3});
    CHECK(grid.occupied_cells()==1&&grid.within(start,1).empty()&&grid.within({1,2,3},.1).empty());
    grid.put(42,Layer::drop,{2,2,3});
    grid.put(CellGrid::geometry,Layer::scenery,{2,2,3});
    CHECK(grid.within({2,2,3},0).size()==2);
    CHECK(ids(grid.within({2,2,3},0,layer(Layer::drop)))==std::set<EntityId>{42});
    CHECK(other.within({2,2,3},1).empty());
    CHECK(grid.erase(id)&&!grid.erase(id)&&!grid.find(id));
    grid.put(7,Layer::actor,{1e12,-1e12,0});
    grid.configure(.25,true);
    CHECK(grid.within({1e12,-1e12,0},1).front().id==7);
    bool refused=false;
    try{grid.put(7,Layer::actor,{NAN,0,0});}catch(const std::invalid_argument&){refused=true;}
    CHECK(refused&&grid.find(7)->position.x==1e12);
    CellGrid globe(4,100);
    const Vec3 north{0,1,0},south{0,-1,0};
    globe.put(1,Layer::actor,north);
    globe.put(2,Layer::actor,south);
    globe.put(3,Layer::actor,{std::sin(.01),0,-std::cos(.01)});
    CHECK(globe.within({-std::sin(.01),0,-std::cos(.01)},2).size()==1);
    CHECK(globe.within(north,200).size()==2);
    CHECK(globe.within(north,std::numbers::pi*100).size()==3);
}
