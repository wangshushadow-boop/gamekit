#pragma once
#include "sphere.hpp"
#include "weather.hpp"
#include <map>
#include <string>

namespace YAML { class Node; }
namespace nautilus {
struct TerrainProfile {
    std::string id;
    double mountain_height_m=0,water_level=0,river_width=0;
    bool operator==(const TerrainProfile&)const=default;
};
struct EcosystemProfile {
    std::string id,tree;
    uint32_t wood_nodes=0,scenery_stride=0;
    bool operator==(const EcosystemProfile&)const=default;
};
// 类型 ID 是目录和存档的稳定引用，外观编号只供客户端选择表现。
struct PlanetType {
    uint32_t id,style,weight;
    TerrainProfile terrain;
    EcosystemProfile ecosystem;
    ClimateTemplate climate;
    std::string actors;
};
using PlanetTypes=std::map<uint32_t,PlanetType>;
PlanetTypes load_planet_types(const std::filesystem::path& root);
TerrainProfile read_terrain(const YAML::Node&);
EcosystemProfile read_ecosystem(const YAML::Node&);

class Planet {
public:
    Planet(const PlanetType& type,uint32_t seed,double radius);
    Planet(uint32_t type_id,uint32_t style,uint32_t seed,double radius,
           const TerrainProfile& terrain,const EcosystemProfile& ecosystem);
    uint32_t type_id()const noexcept{return type_id_;}
    uint32_t style()const noexcept{return style_;}
    uint32_t seed()const noexcept{return seed_;}
    const EcosystemProfile& ecosystem()const noexcept{return ecosystem_;}
    const std::vector<nautilus_terrain_sample>& samples()const noexcept{return samples_;}
    double height(Vec3 p)const noexcept;
    uint32_t surface(Vec3 p)const noexcept;
private:
    friend class SurfaceScene;
    uint32_t type_id_,style_,seed_;
    double radius_;
    EcosystemProfile ecosystem_;
    std::vector<nautilus_terrain_sample> samples_;
};
}
