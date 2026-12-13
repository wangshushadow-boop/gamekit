#include "nautilus/planet.hpp"
#include "nautilus/planet_geometry.hpp"
#include "nautilus/rules/config_document.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>
#include <unordered_set>

namespace nautilus {
namespace {
constexpr double pi=std::numbers::pi;
constexpr uint32_t W=NAUTILUS_TERRAIN_WIDTH,H=NAUTILUS_TERRAIN_HEIGHT;
double smooth(double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);}
double random01(std::mt19937& rng){return double(rng())/4294967296.;}
PlanetProfile load_profile(const YAML::Node& n){
    if(!n.IsMap()||n.size()!=5)throw std::runtime_error("星球配置字段");
    std::unordered_set<std::string> keys{"schema_version","mountain_height_m","water_level","river_width","wood_nodes"};
    for(const auto& row:n)if(!keys.erase(row.first.as<std::string>()))throw std::runtime_error("星球配置重复或未知键");
    auto num=[&](const char* key){const auto v=n[key];if(!v.IsScalar()||v.Tag()!="?")throw std::runtime_error("星球配置数值");
        const auto x=v.as<double>();if(!std::isfinite(x))throw std::runtime_error("星球配置数值");return x;};
    const auto wood=num("wood_nodes");PlanetProfile p{num("mountain_height_m"),num("water_level"),num("river_width"),0};
    if(num("schema_version")!=1||p.mountain_height_m<0||p.mountain_height_m>5||p.water_level<-.7||p.water_level>.7||
        p.river_width<.025||p.river_width>.15||wood<4||wood>12||std::floor(wood)!=wood)throw std::runtime_error("星球配置范围");
    p.wood_nodes=static_cast<uint32_t>(wood);return p;
}

}
Planet::Planet(const std::filesystem::path& root,uint32_t style,uint32_t seed,double radius,const std::string& terrain_yaml):style_(style),seed_(seed),radius_(radius){
    if(style<NAUTILUS_FOREST||style>NAUTILUS_SNOW)throw std::invalid_argument("planet style");
    samples_.resize(W*H);
    constexpr const char* names[]={"forest","ocean","desert","snow"};
    // 已生成地表沿用实例快照中的模板，后续调参只影响新地表。
    profile_=load_profile(terrain_yaml.empty()
        ?load_section(root,std::string("world.terrain.")+names[style-NAUTILUS_FOREST])
        :YAML::Load(terrain_yaml));
    // 地形使用独立随机流，不受战斗、采集或渲染调用顺序影响。
    std::mt19937 rng(seed^0x8f1bbcdcU);
    const double a=random01(rng)*2*pi,b=random01(rng)*2*pi,c=random01(rng)*2*pi;
    const double relief=profile_.mountain_height_m*std::clamp(radius/30.,1.,8.);
    const double frequency=std::clamp(std::sqrt(radius/30.),1.,2.5);
    for(uint32_t iy=0;iy<H;++iy)for(uint32_t ix=0;ix<W;++ix){
        const double theta=iy*pi/(H-1),phi=(ix%(W-1))*2*pi/(W-1);
        const Vec3 p=terrain_direction(ix,iy);
        const double x=p.x*std::cos(a)+p.z*std::sin(a),z=-p.x*std::sin(a)+p.z*std::cos(a);
        double noise=.52*std::sin((4*x+2*p.y)*frequency+b)+.30*std::sin((7*z-3*x)*frequency+c)+.18*std::cos((11*p.y+4*z)*frequency+a);
        if(radius>=90.&&theta*radius<80.){
            // 大星球在出生地步行范围内保留一处盆地，方位随种子旋转。
            const double basin=std::hypot(theta*radius*std::cos(phi-a)-48.,theta*radius*std::sin(phi-a));
            noise=std::lerp(profile_.water_level-.15,noise,smooth((basin-10.)/12.));
        }
        const double ridge=std::max(0.,noise-profile_.water_level);
        // 出生点周围按地表米数留出平地，避免半径放大后留下大片空旷平原。
        // 覆盖住宅周围的完整插值网格，避免外圈坡度插值到出生点。
        const double ring=pi*radius/(H-1);
        const double safe=smooth((theta*radius-std::ceil(11./ring)*ring)/12.);
        // 简化水系：连续的曲折河道带和低地水面，不做真实流域模拟。
        const bool river=std::abs(z+.28*std::sin(5*x+b)+.12*std::sin(9*p.y+c))<profile_.river_width;
        const bool water=noise<profile_.water_level;
        auto& s=samples_[iy*W+ix];
        if(safe>.8&&(water||river)){
            s.height_m=static_cast<float>(-.35*safe);s.surface=river?NAUTILUS_RIVER:NAUTILUS_WATER;
        }else{
            s.height_m=static_cast<float>(relief*ridge*ridge*safe);
            s.surface=s.height_m>relief*.48?NAUTILUS_MOUNTAIN:NAUTILUS_LAND;
        }
    }
}
double Planet::height(Vec3 p)const noexcept{return terrain_height(samples_,radius_,p);}
uint32_t Planet::surface(Vec3 p)const noexcept{return terrain_surface(samples_,p);}
}
