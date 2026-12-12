#include "nautilus/core/timing.hpp"
#include "nautilus/weather.hpp"
#include <yaml-cpp/yaml.h>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <unordered_set>
#include <string_view>

namespace nautilus {
namespace {
void keys(const YAML::Node& node,std::initializer_list<const char*> names){
    if(!node.IsMap()||node.size()!=names.size())throw std::runtime_error("气候配置字段错误");
    std::unordered_set<std::string> expected(names.begin(),names.end());
    for(const auto& row:node)if(!expected.erase(row.first.as<std::string>()))throw std::runtime_error("气候配置未知或重复字段");
}
double number(const YAML::Node& n,double low,double high){
    if(!n.IsScalar()||n.Tag()!="?")throw std::runtime_error("气候数值类型错误");
    const auto v=n.as<double>();if(!std::isfinite(v)||v<low||v>high)throw std::runtime_error("气候数值超限");return v;
}
uint32_t integer(const YAML::Node& n,uint32_t low,uint32_t high){
    const auto v=number(n,low,high);if(std::floor(v)!=v)throw std::runtime_error("气候需要整数");return static_cast<uint32_t>(v);
}
uint64_t mix(uint64_t x)noexcept{
    x+=0x9e3779b97f4a7c15ULL;x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);
}
}
ClimateTemplate load_climate(const std::filesystem::path& path){
    const auto n=YAML::LoadFile(path.string());
    keys(n,{"schema_version","day_length_s","temperature_min_c","temperature_max_c","weather"});
    if(integer(n["schema_version"],1,1)!=1)throw std::runtime_error("气候版本");
    ClimateTemplate c{number(n["day_length_s"],60,86400),number(n["temperature_min_c"],-100,100),number(n["temperature_max_c"],-100,100),{}};
    if(c.temperature_min_c>c.temperature_max_c||!n["weather"].IsSequence()||!n["weather"].size()||n["weather"].size()>6)throw std::runtime_error("气候规则");
    uint32_t seen=0;
    constexpr std::array<std::string_view,6> names{"sunny","rain","sand","snow","fog","storm"};
    for(const auto& row:n["weather"]){
        keys(row,{"type","weight","duration_min_s","duration_max_s","wind_mps","humidity","plant_growth_multiplier","animals_hide"});
        const auto name=row["type"].as<std::string>();uint32_t type=0;
        while(type<names.size()&&name!=names[type])++type;
        if(type==names.size()||(seen&(1u<<type)))throw std::runtime_error("气候天气类型");
        seen|=1u<<type;
        WeatherRule rule{type,integer(row["weight"],1,10000),integer(row["duration_min_s"],5,3600),integer(row["duration_max_s"],5,3600),
            number(row["wind_mps"],0,100),number(row["humidity"],0,1),number(row["plant_growth_multiplier"],0,4),row["animals_hide"].as<bool>()};
        if(rule.duration_min_s>rule.duration_max_s)throw std::runtime_error("气候持续时间");
        c.weather.push_back(rule);
    }
    return c;
}
ClimateTemplate load_planet_climate(const std::filesystem::path& root,uint32_t style){
    if(style<NAUTILUS_FOREST||style>NAUTILUS_SNOW)throw std::invalid_argument("星球风格");
    constexpr const char* names[]={"forest","ocean","desert","snow"};
    return load_climate(root/"templates/climate"/(std::string(names[style-NAUTILUS_FOREST])+".yaml"));
}
WeatherSchedule::WeatherSchedule(const ClimateTemplate& c,uint32_t seed,uint64_t id) noexcept
    :day_length_s_(c.day_length_s),temperature_min_c_(c.temperature_min_c),temperature_max_c_(c.temperature_max_c){
    const auto key=mix(id^uint64_t(seed));
    phase_=mix(key^0x5ea50ULL)%8;
    offset_=double(mix(key^0xa11ceULL)%10000)/10000.;
    for(uint32_t i=0;i<rules_.size();++i){
        const double wet=.5-.5*std::cos((i+.5+phase_)*2*std::numbers::pi/8.);
        const auto weight=[wet](const WeatherRule& r){
            const bool dry=r.type==NAUTILUS_CLEAR || r.type==NAUTILUS_SAND;
            return static_cast<uint32_t>(r.weight*(1+7*(dry?1-wet:wet)));
        };
        uint32_t sum=0;for(const auto& r:c.weather)sum+=weight(r);
        auto pick=mix(key+2*i)%sum;
        for(const auto& r:c.weather){if(pick<weight(r)){rules_[i]=r;break;}pick-=weight(r);}
        const auto& r=rules_[i];
        durations_[i]=r.duration_min_s+static_cast<uint32_t>(mix(key+2*i+1)%(r.duration_max_s-r.duration_min_s+1));
        total_+=durations_[i];
    }
}
WeatherFrame WeatherSchedule::at(uint64_t tick)const noexcept{
    const double seconds=double(tick%(uint64_t(total_)*simulation_hz))*motion_step_s;
    auto remaining=seconds;uint32_t slot=0;
    while(slot+1<rules_.size()&&remaining>=durations_[slot]){remaining-=durations_[slot];++slot;}
    const auto& r=rules_[slot];
    const double day=std::fmod(double(tick)*motion_step_s/day_length_s_+offset_,1.);
    const double warm=.5+.5*std::sin((day-.25)*2*std::numbers::pi);
    const double temperature=temperature_min_c_+(temperature_max_c_-temperature_min_c_)*warm;
    const double moisture=.5-.5*std::cos((slot+remaining/durations_[slot]+phase_)*2*std::numbers::pi/8.);
    return {{temperature,r.wind_mps,r.humidity,durations_[slot]-remaining,day,r.type,static_cast<float>(moisture)},
        r.plant_growth_multiplier,r.animals_hide};
}
WeatherFrame weather_at(const ClimateTemplate& c,uint32_t seed,uint64_t id,uint64_t tick) noexcept{
    return WeatherSchedule(c,seed,id).at(tick);
}
}
