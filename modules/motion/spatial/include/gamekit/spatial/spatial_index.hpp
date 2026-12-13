#pragma once
#include "cell_grid.hpp"
#include "geometry.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gamekit::spatial {
// 每个空间持有自己的派生索引。默认单层、无附加数据、无排序。
template<class Layers=DefaultLayers,class Data=std::monostate>
class SpatialIndex {
public:
    using Layer=typename Layers::Layer;
    using Entry=SpatialEntry<Layer,Data>;
    static_assert(Layers::count>0&&Layers::count<=32);
    static_assert(std::is_nothrow_move_assignable_v<Entry>);

    SpatialIndex(Space space,double width_m,bool indexed=true)
        :space_(space),grid_(width_m),indexed_(indexed){}

    std::size_t size()const noexcept{return entries_.size();}
    std::size_t size(Layer type)const{return counts_.at(static_cast<std::size_t>(type));}
    std::size_t occupied_cells()const noexcept{return grid_.occupied_cells();}
    Cell locate(Vec3 p)const {
        return std::visit([&](const auto& geometry){return grid_.locate(geometry.meters(p));},space_);
    }
    double distance(Vec3 a,Vec3 b)const {
        return std::visit([&](const auto& geometry){return geometry.distance(a,b);},space_);
    }
    std::optional<Entry> find(EntityId id)const {
        const auto it=entries_.find(id);
        if(it==entries_.end())return {};
        return it->second;
    }
    std::optional<Data> payload(EntityId id,Layer type)const {
        const auto it=entries_.find(id);
        if(it==entries_.end()||it->second.layer!=type)return {};
        return it->second.payload;
    }

    void put(EntityId id,Vec3 position,Layer type={},Data data={}){
        const auto index=static_cast<std::size_t>(type);
        if(!id||index>=Layers::count)throw std::invalid_argument("空间对象编号或图层非法");
        if constexpr(requires{Layers::accepts(id,type);}){
            if(!Layers::accepts(id,type))throw std::invalid_argument("编号与图层不匹配");
        }
        const auto cell=locate(position);
        Entry next{id,type,position,cell,std::move(data)};
        auto [it,added]=entries_.try_emplace(id,std::move(next));
        if(added){
            try{if(indexed_)grid_.insert(cell,id);}
            catch(...){entries_.erase(it);throw;}
            ++counts_[index];
            return;
        }
        auto& old=it->second;
        if(old.layer!=type)throw std::logic_error("同一编号变更图层前须先移除");
        // 新格插入成功后才撤销旧归属。格内移动仍刷新精确位置和宿主数据。
        if(indexed_&&old.cell!=cell){
            grid_.insert(cell,id);
            grid_.erase(old.cell,id);
        }
        old=std::move(next);
    }
    bool erase(EntityId id)noexcept {
        const auto it=entries_.find(id);
        if(it==entries_.end())return false;
        if(indexed_)grid_.erase(it->second.cell,id);
        --counts_[static_cast<std::size_t>(it->second.layer)];
        entries_.erase(it);
        return true;
    }
    void clear(Layer type)noexcept {
        for(auto it=entries_.begin();it!=entries_.end();){
            const auto current=it++;
            if(current->second.layer==type)erase(current->first);
        }
    }
    [[nodiscard]] Config config()const noexcept{return {grid_.width(),indexed_};}
    [[nodiscard]] bool validate_config(const Config& next)const {
        if(next.width_m==grid_.width())return true;
        try{
            const detail::CellGrid grid(next.width_m);
            std::visit([&](const auto& geometry){
                for(const auto& [id,e]:entries_)grid.locate(geometry.meters(e.position));
            },space_);
            return true;
        }catch(const std::invalid_argument&){return false;}
    }
    [[nodiscard]] bool apply_config(Config next){
        const bool resize=next.width_m!=grid_.width();
        if(!resize&&next.indexed==indexed_)return true;
        if(!validate_config(next))return false;
        // 先准备全部格坐标和新桶，成功后只替换派生数据，保留宿主附加数据。
        detail::CellGrid grid(next.width_m);
        std::vector<std::pair<Entry*,Cell>> cells;
        if(resize)cells.reserve(entries_.size());
        std::visit([&](const auto& geometry){
            for(auto& [id,e]:entries_){
                Cell cell=e.cell;
                if(resize){
                    cell=grid.locate(geometry.meters(e.position));
                    cells.emplace_back(&e,cell);
                }
                if(next.indexed)grid.insert(cell,id);
            }
        },space_);
        for(auto [entry,cell]:cells)entry->cell=cell;
        grid_=std::move(grid);
        indexed_=next.indexed;
        return true;
    }

    // 粗筛只检查相交的格，允许包含范围外的点。
    std::vector<Entry> box_candidates(Vec3 low_m,Vec3 high_m,LayerMask mask=Layers::default_mask)const {
        return collect({low_m,high_m},mask,[](const Entry&){return true;});
    }
    std::vector<Entry> range_candidates(Vec3 center,double range_m,LayerMask mask=Layers::default_mask)const {
        const auto box=std::visit([&](const auto& g){return range_bounds(g,center,range_m);},space_);
        return box_candidates(box.low,box.high,mask);
    }

    // 精筛包含边界。包围盒使用米制坐标，距离查询使用当前空间的度量。
    std::vector<Entry> bounds(Vec3 low_m,Vec3 high_m,LayerMask mask=Layers::default_mask)const {
        const Bounds box{low_m,high_m};
        return std::visit([&](const auto& g){
            return collect(box,mask,[&](const Entry& e){return box.contains(g.meters(e.position));});
        },space_);
    }
    std::vector<Entry> within(Vec3 center,double range_m,LayerMask mask=Layers::default_mask)const {
        return std::visit([&](const auto& g){
            return collect(range_bounds(g,center,range_m),mask,[&](const Entry& e){
                return g.distance(center,e.position)<=range_m;
            });
        },space_);
    }
    std::vector<EntityId> ids_within(Vec3 center,double range_m,LayerMask mask=Layers::default_mask)const {
        const auto hits=within(center,range_m,mask);
        std::vector<EntityId> ids;
        ids.reserve(hits.size());
        for(const auto& e:hits)ids.push_back(e.id);
        return ids;
    }
    // 等距取最小编号，结果与哈希遍历顺序无关。无需分配或排序候选列表。
    std::optional<Entry> nearest(Vec3 center,double range_m,LayerMask mask=Layers::default_mask)const {
        const Entry* best=nullptr;
        double limit=range_m;
        std::visit([&](const auto& g){
            visit(range_bounds(g,center,range_m),mask,[&](const Entry& e){
                const double d=g.distance(center,e.position);
                if(d<limit||(d==limit&&(!best||e.id<best->id))){
                    limit=d;
                    best=&e;
                }
            });
        },space_);
        if(!best)return {};
        return *best;
    }

private:
    template<class Visit>
    void visit(Bounds box,LayerMask mask,Visit consume)const {
        const auto cells=grid_.covering(box.low,box.high);
        const auto emit=[&](const Entry& e){if(mask&layer(e.layer))consume(e);};
        if(indexed_){
            grid_.visit(cells,[&](EntityId id){emit(entries_.at(id));});
        }else{
            for(const auto& [id,e]:entries_)if(cells.contains(e.cell))emit(e);
        }
    }
    template<class Filter>
    std::vector<Entry> collect(Bounds box,LayerMask mask,Filter accept)const {
        std::vector<Entry> out;
        visit(box,mask,[&](const Entry& e){if(accept(e))out.push_back(e);});
        if constexpr(requires(const Entry& e){Layers::less(e,e);}){
            std::sort(out.begin(),out.end(),[](const Entry& a,const Entry& b){return Layers::less(a,b);});
        }
        return out;
    }
    Space space_;
    detail::CellGrid grid_;
    bool indexed_;
    std::unordered_map<EntityId,Entry> entries_;
    std::array<std::size_t,Layers::count> counts_{};
};
}
