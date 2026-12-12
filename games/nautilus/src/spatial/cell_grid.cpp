#include "nautilus/spatial/spatial_hash.hpp"
#include <tuple>
namespace nautilus {
CellGrid::CellGrid(double width,double radius,bool indexed):width_(width),radius_(radius),indexed_(indexed){
    if(!std::isfinite(width)||width<.25||width>1000||!std::isfinite(radius)||radius<0||radius>1e12)
        throw std::invalid_argument("无效的空间网格参数");
}
Cell CellGrid::key(Vec3 p)const{
    const auto axis=[&](double v){
        const auto scaled=std::floor(v/width_);
        if(!std::isfinite(scaled)||std::abs(scaled)>1e16)throw std::invalid_argument("空间坐标越界");
        return static_cast<int64_t>(scaled);
    };
    return {axis(p.x),axis(p.y),axis(p.z)};
}
Cell CellGrid::locate(Vec3 p)const{
    if(radius_&&!valid_unit(p))throw std::invalid_argument("球面位置必须为单位方向");
    return key(meters(p));
}
std::optional<CellEntry> CellGrid::find(EntityId id)const{
    auto it=entries_.find(id);
    if(it==entries_.end())return {};
    return it->second;
}
std::optional<size_t> CellGrid::slot(EntityId id,Layer type)const{
    const auto it=entries_.find(id);
    if(it==entries_.end()||it->second.layer!=type)return {};
    return it->second.slot;
}
std::vector<EntityId> CellGrid::ids_within(Vec3 center,double range,Layer type)const{
    std::vector<EntityId> out;
    for(const auto& hit:within(center,range,layer(type)))out.push_back(hit.id);
    return out;
}
void CellGrid::configure(double width,bool indexed){
    if(width!=width_){
        CellGrid next(width,radius_,indexed);
        for(const auto& [id,e]:entries_)next.put(id,e.layer,e.position,e.slot);
        *this=std::move(next);
    }
    indexed_=indexed;
}
void CellGrid::link(Cell cell,EntityId id){
    auto [it,added]=buckets_.try_emplace(cell);
    try{it->second.push_back(id);}
    catch(...){if(added)buckets_.erase(it);throw;}
}
void CellGrid::unlink(Cell cell,EntityId id)noexcept{
    auto it=buckets_.find(cell);
    auto& bucket=it->second;
    auto pos=std::find(bucket.begin(),bucket.end(),id);
    *pos=bucket.back();bucket.pop_back();
    if(bucket.empty())buckets_.erase(it);
}
void CellGrid::put(EntityId id,Layer type,Vec3 position,size_t slot){
    const auto prefix=type==Layer::scenery?geometry:type==Layer::nest?anchor:0;
    if(!id||type>=Layer::count||(id&~max_entity_id)!=prefix)
        throw std::invalid_argument("空间对象标识非法");
    const auto cell=locate(position);
    CellEntry next{id,type,position,slot,cell};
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
bool CellGrid::erase(EntityId id)noexcept{
    auto it=entries_.find(id);
    if(it==entries_.end())return false;
    unlink(it->second.cell,id);
    --counts_[static_cast<size_t>(it->second.layer)];
    entries_.erase(it);return true;
}
void CellGrid::clear(Layer type)noexcept{
    for(auto it=entries_.begin();it!=entries_.end();){
        auto current=it++;
        if(current->second.layer==type)erase(current->first);
    }
}
std::vector<CellEntry> CellGrid::bounds(Vec3 low,Vec3 high,LayerMask layers)const{
    if(low.x>high.x||low.y>high.y||low.z>high.z)throw std::invalid_argument("空间范围反向");
    const auto a=key(low),b=key(high);
    std::vector<CellEntry> out;
    const auto append=[&](const CellEntry& e){if(layers&layer(e.layer))out.push_back(e);};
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
std::vector<CellEntry> CellGrid::nearby(Vec3 center,double range,LayerMask layers)const{
    if(!std::isfinite(range)||range<0)throw std::invalid_argument("空间范围非法");
    locate(center);
    const auto p=meters(center);
    const double r=(radius_?std::min(range,2*radius_):std::min(range,4e12))+1e-7;
    return bounds({p.x-r,p.y-r,p.z-r},{p.x+r,p.y+r,p.z+r},layers);
}
std::vector<CellEntry> CellGrid::within(Vec3 center,double range,LayerMask layers)const{
    auto out=nearby(center,range,layers);
    std::erase_if(out,[&](const CellEntry& e){
        if(radius_)return angular(center,e.position)*radius_>range;
        const auto offset=sub(e.position,center);
        return dot(offset,offset)>range*range;
    });
    return out;
}
}
