#pragma once
#include "nautilus/actor/spatial_math.hpp"
#include "nautilus/entity_types.hpp"
#include <array>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace nautilus {
struct Cell {
    int64_t x,y,z;
    bool operator==(const Cell&)const noexcept=default;
};
enum class Layer:uint8_t {actor,resource,bush,building,projectile,drop,scenery,nest,count};
using LayerMask=uint32_t;
constexpr LayerMask layer(Layer value){return 1u<<static_cast<unsigned>(value);}
constexpr auto entity_layers=layer(Layer::scenery)-1;
struct CellEntry {
    EntityId id;
    Layer layer;
    Vec3 position; // 地表为单位方向，普通三维空间为米
    size_t slot;   // 场景内的数组位置，仅用于回查和稳定遍历
    Cell cell;
};

// 每个运行实例独占一份稀疏三维哈希。地表按球心坐标分格，避免经线接缝和极点特例。
class CellGrid {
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
    std::unordered_map<EntityId,CellEntry> entries_;
    std::array<size_t,static_cast<size_t>(Layer::count)> counts_{};
    double width_,radius_;
    bool indexed_;
    Cell key(Vec3 meters)const;
    void unlink(Cell cell,EntityId id)noexcept;
    void link(Cell cell,EntityId id);
    Vec3 meters(Vec3 p)const{return radius_?surface_meters(p,radius_):p;}
public:
    // 地物与出生锚点使用互斥的内部键，不参与实体查询。
    static constexpr EntityId geometry=1ULL<<63,anchor=1ULL<<62;
    explicit CellGrid(double width,double radius=0,bool indexed=true);
    double radius()const{return radius_;}
    size_t size(Layer l)const{return counts_.at(static_cast<size_t>(l));}
    size_t occupied_cells()const{return buckets_.size();}
    std::optional<CellEntry> find(EntityId id)const;
    std::optional<size_t> slot(EntityId id,Layer type)const;
    std::vector<EntityId> ids_within(Vec3 center,double range_m,Layer type)const;
    Cell locate(Vec3 position)const;
    void configure(double width,bool indexed);
    void put(EntityId id,Layer type,Vec3 position,size_t slot=0);
    bool erase(EntityId id)noexcept;
    void clear(Layer type)noexcept;
    // 粗筛采用米制包围盒，适用于扫掠与几何窄相。精确范围查询按弧长或欧氏距离过滤。
    std::vector<CellEntry> bounds(Vec3 low_m,Vec3 high_m,LayerMask layers)const;
    std::vector<CellEntry> nearby(Vec3 center,double range_m,LayerMask layers=entity_layers)const;
    std::vector<CellEntry> within(Vec3 center,double range_m,LayerMask layers=entity_layers)const;
};
}
