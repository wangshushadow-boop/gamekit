#pragma once
#include "gamekit/common/math.hpp"
#include <cstdint>
#include <array>
#include <tuple>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace gamekit::spatial {
using math::Vec3;
using EntityId=uint64_t;
using LayerMask=uint32_t;
template<class Layer> constexpr LayerMask layer(Layer value) noexcept {
    const auto index=static_cast<unsigned>(value);
    return index<32 ? 1u<<index : 0;
}
struct Cell {
    int64_t x,y,z;
    bool operator==(const Cell&)const noexcept=default;
};
template<class Layer>
struct CellEntry {
    EntityId id;
    Layer layer;
    Vec3 position; // 地表为单位方向，普通三维空间为米
    size_t slot;   // 场景内的数组位置，仅用于回查和稳定遍历
    Cell cell;
};

// 每个运行实例独占一份稀疏三维哈希。地表按球心坐标分格，避免经线接缝和极点特例。
template<class Policy>
class CellGrid {
    using Layer=typename Policy::Layer;
    using Entry=CellEntry<Layer>;
    static_assert(Policy::count>0 && Policy::count<=32);
    struct Hash {
        size_t operator()(const Cell& c)const noexcept{
            size_t h=std::hash<int64_t>{}(c.x);
            h^=std::hash<int64_t>{}(c.y)+0x9e3779b9+(h<<6)+(h>>2);
            h^=std::hash<int64_t>{}(c.z)+0x9e3779b9+(h<<6)+(h>>2);
            return h;
        }
    };
    using Bucket=std::vector<EntityId>;
    std::unordered_map<Cell,Bucket,Hash> buckets_;
    std::unordered_map<EntityId,Entry> entries_;
    std::array<size_t,Policy::count> counts_{};
    double width_,radius_;
    bool indexed_;
    Cell key(Vec3 meters)const;
    void unlink(Cell cell,EntityId id)noexcept;
    void link(Cell cell,EntityId id);
    Vec3 meters(Vec3 p)const{return radius_?math::surface_meters(p,radius_):p;}
public:
    explicit CellGrid(double width,double radius=0,bool indexed=true);
    double radius()const{return radius_;}
    size_t size(Layer l)const{return counts_.at(static_cast<size_t>(l));}
    size_t occupied_cells()const{return buckets_.size();}
    std::optional<Entry> find(EntityId id)const;
    std::optional<size_t> slot(EntityId id,Layer type)const;
    std::vector<EntityId> ids_within(Vec3 center,double range_m,Layer type)const;
    Cell locate(Vec3 position)const;
    void configure(double width,bool indexed);
    void put(EntityId id,Layer type,Vec3 position,size_t slot=0);
    bool erase(EntityId id)noexcept;
    void clear(Layer type)noexcept;
    // 粗筛采用米制包围盒，适用于扫掠与几何窄相。精确范围查询按弧长或欧氏距离过滤。
    std::vector<Entry> bounds(Vec3 low_m,Vec3 high_m,LayerMask layers)const;
    std::vector<Entry> nearby(Vec3 center,double range_m,LayerMask layers=Policy::default_mask)const;
    std::vector<Entry> within(Vec3 center,double range_m,LayerMask layers=Policy::default_mask)const;
};

template<class Policy>
CellGrid<Policy>::CellGrid(double width,double radius,bool indexed):width_(width),radius_(radius),indexed_(indexed){
    if(!std::isfinite(width)||width<=0||!std::isfinite(radius)||radius<0)
        throw std::invalid_argument("无效的空间网格参数");
}
template<class Policy>
Cell CellGrid<Policy>::key(Vec3 p)const{
    const auto axis=[&](double v){
        const auto scaled=std::floor(v/width_);
        if(!std::isfinite(scaled)||std::abs(scaled)>1e16)throw std::invalid_argument("空间坐标越界");
        return static_cast<int64_t>(scaled);
    };
    return {axis(p.x),axis(p.y),axis(p.z)};
}
template<class Policy>
Cell CellGrid<Policy>::locate(Vec3 p)const{
    if(radius_&&!math::valid_unit(p))throw std::invalid_argument("球面位置必须为单位方向");
    return key(meters(p));
}
template<class Policy>
std::optional<typename CellGrid<Policy>::Entry> CellGrid<Policy>::find(EntityId id)const{
    auto it=entries_.find(id);
    if(it==entries_.end())return {};
    return it->second;
}
template<class Policy>
std::optional<size_t> CellGrid<Policy>::slot(EntityId id,Layer type)const{
    const auto it=entries_.find(id);
    if(it==entries_.end()||it->second.layer!=type)return {};
    return it->second.slot;
}
template<class Policy>
std::vector<EntityId> CellGrid<Policy>::ids_within(Vec3 center,double range,Layer type)const{
    std::vector<EntityId> out;
    for(const auto& hit:within(center,range,layer(type)))out.push_back(hit.id);
    return out;
}
template<class Policy>
void CellGrid<Policy>::configure(double width,bool indexed){
    if(width!=width_){
        CellGrid next(width,radius_,indexed);
        for(const auto& [id,e]:entries_)next.put(id,e.layer,e.position,e.slot);
        *this=std::move(next);
    }
    indexed_=indexed;
}
template<class Policy>
void CellGrid<Policy>::link(Cell cell,EntityId id){
    auto [it,added]=buckets_.try_emplace(cell);
    try{it->second.push_back(id);}
    catch(...){if(added)buckets_.erase(it);throw;}
}
template<class Policy>
void CellGrid<Policy>::unlink(Cell cell,EntityId id)noexcept{
    auto it=buckets_.find(cell);
    auto& bucket=it->second;
    auto pos=std::find(bucket.begin(),bucket.end(),id);
    *pos=bucket.back();bucket.pop_back();
    if(bucket.empty())buckets_.erase(it);
}
template<class Policy>
void CellGrid<Policy>::put(EntityId id,Layer type,Vec3 position,size_t slot){
    if(!id||static_cast<size_t>(type)>=Policy::count||!Policy::accepts(id,type))
        throw std::invalid_argument("空间对象标识非法");
    const auto cell=locate(position);
    Entry next{id,type,position,slot,cell};
    auto [it,added]=entries_.try_emplace(id,next);
    auto& old=it->second;
    if(added){
        try{link(cell,id);}catch(...){entries_.erase(it);throw;}
        ++counts_[static_cast<size_t>(type)];
        return;
    }
    if(old.layer!=type)throw std::logic_error("实体空间类型冲突");
    // 先插入再撤销，跨多格移动也只保留一个归属。格内移动仍更新精确位置。
    if(old.cell!=cell){link(cell,id);unlink(old.cell,id);}
    old=next;
}
template<class Policy>
bool CellGrid<Policy>::erase(EntityId id)noexcept{
    auto it=entries_.find(id);
    if(it==entries_.end())return false;
    unlink(it->second.cell,id);
    --counts_[static_cast<size_t>(it->second.layer)];
    entries_.erase(it);return true;
}
template<class Policy>
void CellGrid<Policy>::clear(Layer type)noexcept{
    for(auto it=entries_.begin();it!=entries_.end();){
        auto current=it++;
        if(current->second.layer==type)erase(current->first);
    }
}
template<class Policy>
std::vector<typename CellGrid<Policy>::Entry> CellGrid<Policy>::bounds(Vec3 low,Vec3 high,LayerMask layers)const{
    if(low.x>high.x||low.y>high.y||low.z>high.z)throw std::invalid_argument("空间范围反向");
    const auto a=key(low),b=key(high);
    std::vector<Entry> out;
    const auto append=[&](const Entry& e){if(layers&layer(e.layer))out.push_back(e);};
    const auto bucket=[&](const Bucket& ids){for(auto id:ids)append(entries_.at(id));};
    const auto count=static_cast<long double>(b.x-a.x+1)*(b.y-a.y+1)*(b.z-a.z+1);
    // 大查询或稀疏空间遍历已有格，避免遍历整片空域。关闭加速只改变遍历路径。
    const auto inside=[&](Cell c){
        return c.x>=a.x&&c.x<=b.x&&c.y>=a.y&&c.y<=b.y&&c.z>=a.z&&c.z<=b.z;
    };
    if(!indexed_){
        for(const auto& [id,e]:entries_)if(inside(e.cell))append(e);
    }else if(count>buckets_.size()*2+32){
        for(const auto& [cell,ids]:buckets_)if(inside(cell))bucket(ids);
    }else{
        for(auto x=a.x;x<=b.x;++x)for(auto y=a.y;y<=b.y;++y)for(auto z=a.z;z<=b.z;++z){
            auto it=buckets_.find({x,y,z});
            if(it!=buckets_.end())bucket(it->second);
        }
    }
    std::sort(out.begin(),out.end(),[](const auto& l,const auto& r){
        return std::tie(l.layer,l.slot,l.id)<std::tie(r.layer,r.slot,r.id);
    });
    return out;
}
template<class Policy>
std::vector<typename CellGrid<Policy>::Entry> CellGrid<Policy>::nearby(Vec3 center,double range,LayerMask layers)const{
    if(!std::isfinite(range)||range<0)throw std::invalid_argument("空间范围非法");
    locate(center);
    const auto p=meters(center);
    const double r=(radius_?std::min(range,2*radius_):range)+1e-7;
    return bounds({p.x-r,p.y-r,p.z-r},{p.x+r,p.y+r,p.z+r},layers);
}
template<class Policy>
std::vector<typename CellGrid<Policy>::Entry> CellGrid<Policy>::within(Vec3 center,double range,LayerMask layers)const{
    auto out=nearby(center,range,layers);
    std::erase_if(out,[&](const Entry& e){
        if(radius_)return math::angular(center,e.position)*radius_>range;
        const auto offset=math::sub(e.position,center);
        return math::dot(offset,offset)>range*range;
    });
    return out;
}
}
