#pragma once
#include "sphere.hpp"
#include <filesystem>
#include <vector>
#include <string>
namespace nautilus {
struct PlanetProfile {
    double mountain_height_m,water_level,river_width;
    uint32_t wood_nodes;
};
class Planet {
public:
    Planet(const std::filesystem::path& root,uint32_t style,uint32_t seed,double radius,const std::string& terrain_yaml={});
    uint32_t style()const noexcept{return style_;}
    uint32_t seed()const noexcept{return seed_;}
    uint32_t wood_nodes()const noexcept{return profile_.wood_nodes;}
    const std::vector<nautilus_terrain_sample>& samples()const noexcept{return samples_;}
    double height(Vec3 p)const noexcept;
    uint32_t surface(Vec3 p)const noexcept;
private:
    uint32_t style_,seed_;
    double radius_,home_cos_,home_sin_;
    PlanetProfile profile_{0,0,0,2};
    std::vector<nautilus_terrain_sample> samples_;
};
}
