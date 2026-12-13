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
void keys(const YAML::Node& n,std::initializer_list<const char*> fields){
    if(!n.IsMap()||n.size()!=fields.size())throw std::runtime_error("星球配置字段不完整");
    std::unordered_set<std::string> expected(fields.begin(),fields.end());
    for(const auto& row:n)if(!expected.erase(row.first.as<std::string>()))throw std::runtime_error("星球配置重复或未知键");
}
double number(const YAML::Node& n,double low,double high){
    if(!n.IsScalar()||n.Tag()!="?")throw std::runtime_error("星球配置数值类型错误");
    const auto x=n.as<double>();
    if(!std::isfinite(x)||x<low||x>high)throw std::runtime_error("星球配置数值超出范围");
    return x;
}
uint32_t integer(const YAML::Node& n,uint32_t low,uint32_t high){
    const auto x=number(n,low,high);
    if(x!=std::floor(x))throw std::runtime_error("星球配置必须为整数");
    return static_cast<uint32_t>(x);
}
std::string identifier(const YAML::Node& n){
    if(!n.IsScalar()||n.Scalar().empty())throw std::runtime_error("星球定义缺少标识");
    return n.Scalar();
}
template<class T> const T& resolve(const std::map<std::string,T>& profiles,const YAML::Node& reference){
    const auto id=identifier(reference);
    const auto it=profiles.find(id);
    if(it==profiles.end())throw std::runtime_error("星球类型引用未知定义 "+id);
    return it->second;
}
}
TerrainProfile read_terrain(const YAML::Node& n){
    keys(n,{"id","mountain_height_m","water_level","river_width"});
    return {identifier(n["id"]),number(n["mountain_height_m"],0,5),number(n["water_level"],-.7,.7),
        number(n["river_width"],.025,.15)};
}
EcosystemProfile read_ecosystem(const YAML::Node& n){
    keys(n,{"id","wood_nodes","tree","scenery_stride"});
    const auto tree=n["tree"].as<std::string>();
    if(tree!="broadleaf"&&tree!="pine"&&tree!="dry")throw std::runtime_error("未知的生态树种 "+tree);
    constexpr auto starter=NAUTILUS_STARTER_RESOURCES/2;
    return {identifier(n["id"]),tree,integer(n["wood_nodes"],starter,NAUTILUS_GENERATED_RESOURCES-starter),
        integer(n["scenery_stride"],1,100)};
}
PlanetTypes load_planet_types(const std::filesystem::path& root){
    std::map<std::string,TerrainProfile> terrain;
    std::map<std::string,EcosystemProfile> ecosystems;
    for(const auto& row:load_section(root,"world.terrain")){
        auto t=read_terrain(row);
        if(!terrain.emplace(t.id,t).second)throw std::runtime_error("重复的地形标识");
    }
    for(const auto& row:load_section(root,"world.ecosystems")){
        auto e=read_ecosystem(row);
        if(!ecosystems.emplace(e.id,e).second)throw std::runtime_error("重复的生态标识");
    }
    const auto climates=load_climates(root);
    std::map<std::string,std::string> spawns;
    for(const auto& row:load_section(root,"world.spawns")){
        keys(row,{"id","actors"});
        if(!row["actors"].IsSequence())throw std::invalid_argument("出生组需要角色列表");
        spawns.emplace(identifier(row["id"]),YAML::Dump(row["actors"]));
    }
    PlanetTypes types;
    bool weighted=false;
    for(const auto& row:load_section(root,"world.types")){
        keys(row,{"id","style","weight","terrain","ecosystem","climate","spawns"});
        const auto id=integer(row["id"],1,UINT32_MAX);
        PlanetType type{id,integer(row["style"],1,4),integer(row["weight"],0,10000),
            resolve(terrain,row["terrain"]),resolve(ecosystems,row["ecosystem"]),resolve(climates,row["climate"]),
            resolve(spawns,row["spawns"])};
        weighted|=type.weight>0;
        if(!types.emplace(id,std::move(type)).second)throw std::runtime_error("重复的星球类型 ID");
    }
    if(!weighted)throw std::runtime_error("至少一个星球类型需要正生成权重");
    return types;
}
Planet::Planet(const PlanetType& type,uint32_t seed,double radius)
    :Planet(type.id,type.style,seed,radius,type.terrain,type.ecosystem){}
Planet::Planet(uint32_t type_id,uint32_t style,uint32_t seed,double radius,
               const TerrainProfile& terrain,const EcosystemProfile& ecosystem)
    :type_id_(type_id),style_(style),seed_(seed),radius_(radius),ecosystem_(ecosystem),samples_(W*H){
    // 地形使用独立随机流，不受战斗、采集或渲染调用顺序影响。
    std::mt19937 rng(seed^0x8f1bbcdcU);
    const double a=random01(rng)*2*pi,b=random01(rng)*2*pi,c=random01(rng)*2*pi;
    const double relief=terrain.mountain_height_m*std::clamp(radius/30.,1.,8.);
    const double frequency=std::clamp(std::sqrt(radius/30.),1.,2.5);
    for(uint32_t iy=0;iy<H;++iy)for(uint32_t ix=0;ix<W;++ix){
        const double theta=iy*pi/(H-1),phi=(ix%(W-1))*2*pi/(W-1);
        const Vec3 p=terrain_direction(ix,iy);
        const double x=p.x*std::cos(a)+p.z*std::sin(a),z=-p.x*std::sin(a)+p.z*std::cos(a);
        double noise=.52*std::sin((4*x+2*p.y)*frequency+b)+.30*std::sin((7*z-3*x)*frequency+c)+.18*std::cos((11*p.y+4*z)*frequency+a);
        if(radius>=90.&&theta*radius<80.){
            // 大星球在出生地步行范围内保留一处盆地，方位随种子旋转。
            const double basin=std::hypot(theta*radius*std::cos(phi-a)-48.,theta*radius*std::sin(phi-a));
            noise=std::lerp(terrain.water_level-.15,noise,smooth((basin-10.)/12.));
        }
        const double ridge=std::max(0.,noise-terrain.water_level);
        // 出生点周围按地表米数留出平地，避免半径放大后留下大片空旷平原。
        // 覆盖住宅周围的完整插值网格，避免外圈坡度插值到出生点。
        const double ring=pi*radius/(H-1);
        const double safe=smooth((theta*radius-std::ceil(11./ring)*ring)/12.);
        // 简化水系：连续的曲折河道带和低地水面，不做真实流域模拟。
        const bool river=std::abs(z+.28*std::sin(5*x+b)+.12*std::sin(9*p.y+c))<terrain.river_width;
        const bool water=noise<terrain.water_level;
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
