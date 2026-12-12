#pragma once
#include "index_types.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace gamekit::spatial::detail {
struct CellRange {
    Cell low,high;
    bool contains(Cell c)const noexcept {
        return low.x<=c.x&&c.x<=high.x&&low.y<=c.y&&c.y<=high.y&&low.z<=c.z&&c.z<=high.z;
    }
};

// 仅处理米制坐标和编号，不解释距离、图层或业务数据。
class CellGrid {
    struct Hash {
        std::size_t operator()(Cell c)const noexcept {
            std::size_t h=std::hash<std::int64_t>{}(c.x);
            h^=std::hash<std::int64_t>{}(c.y)+0x9e3779b9+(h<<6)+(h>>2);
            h^=std::hash<std::int64_t>{}(c.z)+0x9e3779b9+(h<<6)+(h>>2);
            return h;
        }
    };
    using Bucket=std::vector<EntityId>;
    std::unordered_map<Cell,Bucket,Hash> buckets_;
    double width_;
    static constexpr double max_cell=1e16;
public:
    explicit CellGrid(double width):width_(width){
        if(!std::isfinite(width)||width<=0)throw std::invalid_argument("格宽必须为有限正数");
    }
    double width()const noexcept{return width_;}
    std::size_t occupied_cells()const noexcept{return buckets_.size();}
    Cell locate(Vec3 p)const {
        const auto axis=[&](double v){
            const double key=std::floor(v/width_);
            if(!std::isfinite(key)||std::abs(key)>max_cell)throw std::invalid_argument("空间坐标越界");
            return static_cast<std::int64_t>(key);
        };
        return {axis(p.x),axis(p.y),axis(p.z)};
    }
    CellRange covering(Vec3 low,Vec3 high)const {
        if(!(low.x<=high.x&&low.y<=high.y&&low.z<=high.z))throw std::invalid_argument("查询范围非法");
        // 大范围查询可以跨过可存储坐标的边界。
        const auto axis=[&](double v){
            return static_cast<std::int64_t>(std::clamp(std::floor(v/width_),-max_cell,max_cell));
        };
        return {{axis(low.x),axis(low.y),axis(low.z)},{axis(high.x),axis(high.y),axis(high.z)}};
    }
    void insert(Cell cell,EntityId id){
        auto [it,added]=buckets_.try_emplace(cell);
        try{it->second.push_back(id);}
        catch(...){if(added)buckets_.erase(it);throw;}
    }
    void erase(Cell cell,EntityId id)noexcept {
        const auto it=buckets_.find(cell);
        auto& bucket=it->second;
        const auto pos=std::find(bucket.begin(),bucket.end(),id);
        *pos=bucket.back();
        bucket.pop_back();
        if(bucket.empty())buckets_.erase(it);
    }
    template<class Visit>
    void visit(CellRange range,Visit visit_id)const {
        const auto [a,b]=range;
        const auto count=static_cast<long double>(b.x-a.x+1)*(b.y-a.y+1)*(b.z-a.z+1);
        // 大范围只遍历已占用格，避免扫描大片空域。
        if(count>buckets_.size()*2+32){
            for(const auto& [cell,ids]:buckets_)
                if(range.contains(cell))for(auto id:ids)visit_id(id);
            return;
        }
        for(auto x=a.x;x<=b.x;++x)for(auto y=a.y;y<=b.y;++y)for(auto z=a.z;z<=b.z;++z){
            const auto it=buckets_.find({x,y,z});
            if(it!=buckets_.end())for(auto id:it->second)visit_id(id);
        }
    }
};
}
