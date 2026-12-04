#include "nautilus/spatial/spatial_hash.hpp"
#include <cstdlib>
#include <iostream>
#include <random>
#include <algorithm>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(){
    SpatialHash index(4);
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> pos(-100,100);
    std::vector<Vec3> points;
    for(size_t i=0;i<2000;++i){points.push_back({pos(rng),pos(rng),pos(rng)});index.update(i,points.back());}
    std::vector<size_t> out;
    // 随机位置及不同半径与全量真值比较；允许保守额外候选，不允许漏检。
    for(int k=0;k<100;++k){
        const Vec3 p{pos(rng),pos(rng),pos(rng)};
        const double r=1+k*.5;
        index.near(p,r,out);
        CHECK(std::is_sorted(out.begin(),out.end())&&std::adjacent_find(out.begin(),out.end())==out.end());
        for(size_t i=0;i<points.size();++i){
            const auto q=points[i];
            if(std::abs(q.x-p.x)<=r&&std::abs(q.y-p.y)<=r&&std::abs(q.z-p.z)<=r)
                CHECK(std::binary_search(out.begin(),out.end(),i));
        }
    }
    index.update(0,{1000,-1000,0});index.near({1000,-1000,0},.01,out);
    CHECK(out.size()==1&&out[0]==0);
    index.near({0,0,0},10000,out);CHECK(out.size()==points.size());
    index.clear(4);index.update(0,{-4.01,-4,0});index.near({-4, -4,0},.02,out);CHECK(out.size()==1);
    return 0;
}
