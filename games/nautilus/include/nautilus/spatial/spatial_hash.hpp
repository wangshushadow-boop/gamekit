#pragma once
#include "nautilus/sphere.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <unordered_map>
#include <vector>
namespace nautilus {
// 球心世界坐标（米）的保守粗筛；结果按原数组顺序排序以保持确定性。
class SpatialHash {
    struct Cell {
        int64_t x,y,z;
        bool operator==(const Cell&)const noexcept=default;
    };
    struct Hash {
        size_t operator()(const Cell& c)const noexcept{
            size_t h=std::hash<int64_t>{}(c.x);
            h^=std::hash<int64_t>{}(c.y)+0x9e3779b9+(h<<6)+(h>>2);
            h^=std::hash<int64_t>{}(c.z)+0x9e3779b9+(h<<6)+(h>>2);
            return h;
        }
    };
public:
    explicit SpatialHash(double cell=4):cell_(cell){}
    void clear(double cell){cells_.clear();entries_.clear();cell_=cell;}
    size_t size() const noexcept{return entries_.size();}
    void update(size_t id,Vec3 p){
        const auto next=key(p);
        if(id==entries_.size()){
            entries_.push_back(next);
            try{cells_[next].push_back(id);}catch(...){entries_.pop_back();throw;}
            return;
        }
        if(id>entries_.size())throw std::logic_error("spatial index gap");
        const auto old=entries_[id];if(old==next)return;
        // 仅跨单元时更新；先插入新位置，分配失败保留旧索引。
        cells_[next].push_back(id);
        auto it=cells_.find(old);
        auto& bucket=it->second;
        const auto pos=std::find(bucket.begin(),bucket.end(),id);
        if(pos!=bucket.end()){*pos=bucket.back();bucket.pop_back();}
        if(bucket.empty())cells_.erase(it);
        entries_[id]=next;
    }
    void query(Vec3 lo,Vec3 hi,std::vector<size_t>& out) const{
        out.clear();
        const auto a=key(lo),b=key(hi);
        const long double count=(static_cast<long double>(b.x)-a.x+1)*(static_cast<long double>(b.y)-a.y+1)*(static_cast<long double>(b.z)-a.z+1);
        const auto in=[&](Cell c){return c.x>=a.x&&c.x<=b.x&&c.y>=a.y&&c.y<=b.y&&c.z>=a.z&&c.z<=b.z;};
        // 大范围查询扫描已占用单元，不遍历无限空网格。
        if(count>static_cast<long double>(cells_.size())*2+32){
            for(const auto& [cell,ids]:cells_)if(in(cell))out.insert(out.end(),ids.begin(),ids.end());
        }else{
            for(auto x=a.x;x<=b.x;++x)for(auto y=a.y;y<=b.y;++y)for(auto z=a.z;z<=b.z;++z){
                const auto it=cells_.find({x,y,z});
                if(it!=cells_.end())out.insert(out.end(),it->second.begin(),it->second.end());
            }
        }
        std::sort(out.begin(),out.end());
    }
    void near(Vec3 p,double radius,std::vector<size_t>& out)const{
        query({p.x-radius,p.y-radius,p.z-radius},{p.x+radius,p.y+radius,p.z+radius},out);
    }
private:
    Cell key(Vec3 p)const{
        const auto axis=[&](double v){
            const auto scaled=std::floor(v/cell_);
            if(!std::isfinite(scaled)||std::abs(scaled)>1e12)throw std::runtime_error("spatial position");
            return static_cast<int64_t>(scaled);
        };
        return {axis(p.x),axis(p.y),axis(p.z)};
    }
    double cell_;
    std::unordered_map<Cell,std::vector<size_t>,Hash> cells_;
    std::vector<Cell> entries_;
};
}
