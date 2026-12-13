#include "nautilus/core/timing.hpp"
#include "nautilus/weather.hpp"
#include "nautilus/rules/config_document.hpp"
#include <array>
#include <cmath>
#include <span>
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
gamekit::weather::Climate make_climate(const ClimateTemplate& c){
    // 气候模板已校验类型唯一。按配置顺序抽取，晴天和沙尘偏向旱季。
    std::array<gamekit::weather::WeatherRule,NAUTILUS_STORM+1> rules{};
    for(size_t i=0;i<c.weather.size();++i){
        const auto& r=c.weather[i];
        if(r.type>NAUTILUS_STORM)throw std::invalid_argument("气候天气类型");
        rules.at(i)={r.type,r.weight,r.duration_min_s,r.duration_max_s,r.wind_mps,r.humidity,
            r.type==NAUTILUS_CLEAR || r.type==NAUTILUS_SAND};
    }
    return {c.day_length_s,c.temperature_min_c,c.temperature_max_c,std::span(rules).first(c.weather.size())};
}
ClimateTemplate read_climate(const YAML::Node& n){
    keys(n,{"id","day_length_s","temperature_min_c","temperature_max_c","weather"});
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
}

std::map<std::string,ClimateTemplate> load_climates(const std::filesystem::path& root){
    std::map<std::string,ClimateTemplate> climates;
    for(const auto& n:load_section(root,"world.weather")){
        const auto id=n["id"].as<std::string>();
        if(id.empty()||!climates.emplace(id,read_climate(n)).second)throw std::runtime_error("气候标识无效或重复");
    }
    return climates;
}
WeatherSchedule::WeatherSchedule(const ClimateTemplate& c,uint32_t seed,uint64_t id)
    :schedule_(make_climate(c),id^uint64_t(seed),simulation_hz){
    for(const auto& r:c.weather)effects_.at(r.type)={r.plant_growth_multiplier,r.animals_hide};
}
void WeatherSchedule::apply_config(const ClimateTemplate& c){
    if(!schedule_.apply_config(make_climate(c)))throw std::invalid_argument("气候规则");
    for(const auto& r:c.weather)effects_.at(r.type)={r.plant_growth_multiplier,r.animals_hide};
}
WeatherFrame WeatherSchedule::at(uint64_t tick)const noexcept{
    const auto w=schedule_.at(tick);
    const auto& effects=effects_[w.type];
    return {{w.temperature_c,w.wind_mps,w.humidity,w.remaining_s,w.day_fraction,w.type,static_cast<float>(w.seasonal_moisture)},
        effects.plant_growth_multiplier,effects.animals_hide};
}
WeatherFrame weather_at(const ClimateTemplate& c,uint32_t seed,uint64_t id,uint64_t tick){
    return WeatherSchedule(c,seed,id).at(tick);
}
}
