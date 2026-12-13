#include "nautilus/spatial/scene_grid.hpp"
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace {
std::set<EntityId> ids(const std::vector<SceneIndex::Entry>& rows){
    std::set<EntityId> result;
    for(const auto& row:rows)CHECK(result.insert(row.id).second);
    return result;
}
void compare(gamekit::spatial::Space space,double radius){
    SceneIndex grid(space,4);
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> random(-100,100);
    auto position=[&]{
        const Vec3 p{random(rng),random(rng),random(rng)};
        return radius?scale(p,1/std::sqrt(dot(p,p))):p;
    };
    std::vector<Vec3> points;
    for(size_t i=0;i<2000;++i){
        points.push_back(position());
        grid.put(i+1,points.back(),Layer::actor,i);
    }
    // 每轮跨多格搬移，对比全量距离真值，同时检查稳定顺序、无遗漏和无重复。
    for(unsigned step=0;step<160;++step){
        if(step==60)CHECK(grid.apply_config({.25,true}));
        if(step==110)CHECK(grid.apply_config({9,false}));
        const auto index=rng()%points.size();
        points[index]=position();grid.put(index+1,points[index],Layer::actor,index);
        const auto p=position();
        const auto range=step*1.5;
        const auto hits=grid.within(p,range);
        size_t j=0;
        for(size_t i=0;i<points.size();++i){
            const auto delta=sub(points[i],p);
            const double distance=radius?angular(points[i],p)*radius:std::sqrt(dot(delta,delta));
            if(distance<=range){
                CHECK(j<hits.size()&&hits[j].id==i+1&&hits[j].payload==i);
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
    compare(CartesianSpace{},0);
    compare(SphericalSpace{64},64);
    // 合法的非精确单位向量必须按方向入格。极近点、同向点及远距离边界共用业务弧长。
    for(bool indexed:{false,true}){
        SceneIndex surface(SphericalSpace{256},.25,indexed);
        const Vec3 up{0,1,0},scaled{0,1.0009,0};
        const auto edge=150.03/256;
        const auto outside=scale({std::sin(edge),std::cos(edge),0},.9991);
        const Vec3 close{9e-7,1,0};
        surface.put(1,scaled,Layer::actor);
        surface.put(2,close,Layer::actor);
        surface.put(3,outside,Layer::actor);
        CHECK(surface.locate(up)==surface.locate(scaled));
        CHECK(surface.ids_within(up,0,layer(Layer::actor))==std::vector<EntityId>{1});
        for(double limit:{.0001,.1,150.,150.04}){
            const auto actual=ids(surface.within(up,limit));
            for(auto id:{1,2,3})CHECK(actual.contains(id)==(angular(up,surface.find(id)->position)*256<=limit));
        }
        CHECK(!ids(surface.within(up,150)).contains(3));
        CHECK(surface.payload(1,Layer::actor)==0&&!surface.payload(1,Layer::resource));
    }
    SceneIndex grid(CartesianSpace{},4),other(CartesianSpace{},4);
    const EntityId id=(1ULL<<53)-1;
    const Vec3 start{-4.01,-4,0};
    grid.put(id,start,Layer::actor);
    CHECK(grid.find(id)->cell==(Cell{-2,-1,0}));
    CHECK(grid.within({-4,-4,0},.02).size()==1);
    grid.put(id,{1,2,3},Layer::actor);
    grid.put(id,{2,2,3},Layer::actor);
    CHECK(grid.occupied_cells()==1&&grid.within(start,1).empty()&&grid.within({1,2,3},.1).empty());
    grid.put(42,{2,2,3},Layer::drop);
    grid.put(SceneLayers::geometry,{2,2,3},Layer::scenery);
    CHECK(grid.within({2,2,3},0).size()==2);
    CHECK(ids(grid.within({2,2,3},0,layer(Layer::drop)))==std::set<EntityId>{42});
    CHECK(other.within({2,2,3},1).empty());
    CHECK(grid.erase(id)&&!grid.erase(id)&&!grid.find(id));
    grid.put(7,{1e12,-1e12,0},Layer::actor);
    CHECK(grid.apply_config({.25,true}));
    CHECK(grid.within({1e12,-1e12,0},1).front().id==7);
    bool refused=false;
    try{grid.put(7,{NAN,0,0},Layer::actor);}catch(const std::invalid_argument&){refused=true;}
    CHECK(refused&&grid.find(7)->position.x==1e12);
    SceneIndex globe(SphericalSpace{100},4);
    const Vec3 north{0,1,0},south{0,-1,0};
    globe.put(1,north,Layer::actor);
    globe.put(2,south,Layer::actor);
    globe.put(3,{std::sin(.01),0,-std::cos(.01)},Layer::actor);
    CHECK(globe.within({-std::sin(.01),0,-std::cos(.01)},2).size()==1);
    CHECK(globe.within(north,200).size()==2);
    CHECK(globe.within(north,std::numbers::pi*100).size()==3);
}
