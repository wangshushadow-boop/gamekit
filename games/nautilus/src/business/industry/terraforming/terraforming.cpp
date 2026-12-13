#include "nautilus/business/industry/terraforming.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/nautilus_api.h"
#include <algorithm>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::industry::terraforming {
namespace terrain=gamekit::terrain;
namespace water=gamekit::water;

bool valid_anchor(uint32_t id){
    constexpr uint32_t width=NAUTILUS_TERRAIN_WIDTH,height=NAUTILUS_TERRAIN_HEIGHT;
    static_assert((width-1)%columns==0&&(height-2)%rows==0);
    if(!id)return false;
    const auto x=(id-1)%width,y=(id-1)/width;
    return x<width-1&&x%columns==0&&y>0&&y<height-1&&(y-1)%rows==0;
}

namespace {
constexpr uint32_t count=columns*rows;

terrain::TerrainSnapshot grid(const TerrainView& v){
    return {columns,rows,v.heights_cm,{},v.cavities};
}

// 每块为封闭小流域，块内四邻连通，每条边每秒最多交换一立方米。
water::WaterSnapshot basin(const TerrainView& v){
    water::WaterConfig config;
    for(uint32_t i=0;i<count;++i){
        config.regions.push_back({v.heights_cm[i]/100.});
        if(i%columns)config.boundaries.push_back({i-1,i,1});
        if(i>=columns)config.boundaries.push_back({i-columns,i,1});
    }
    return {std::move(config),v.volumes_m3};
}

bool valid(const TerrainView& v){
    return v.planet&&valid_anchor(v.region_id)&&v.revision&&v.revision<UINT64_MAX&&
           terrain::Terrain{}.restore(grid(v))&&water::Water{}.restore(basin(v));
}

int64_t solid_height(const TerrainView& v,uint32_t i){
    int64_t result=v.heights_cm[i];
    const auto it=v.cavities.find({i%columns,i/columns});
    if(it!=v.cavities.end())
        for(const auto& hole:it->second)result-=int64_t(hole.ceiling)-hole.floor;
    return result;
}
}

std::optional<double> TerrainView::level_m(uint32_t cell)const{
    if(cell>=heights_cm.size()||cell>=volumes_m3.size())return {};
    return heights_cm[cell]/100.+volumes_m3[cell];
}

bool TerrainView::passable(uint32_t cell)const{
    return cell<heights_cm.size()&&cell<volumes_m3.size()&&volumes_m3[cell]==0;
}

bool TerrainView::supports(uint32_t cell,int32_t base_cm)const{
    return passable(cell)&&heights_cm[cell]==base_cm;
}

bool Service::create(uint64_t planet,uint32_t id,std::vector<int32_t> heights,std::vector<double> volumes){
    if(volumes.empty())volumes.resize(count);
    TerrainView block{planet,id,1,std::move(heights),std::move(volumes),{}};
    return valid(block)&&regions_.emplace(std::pair{planet,id},std::move(block)).second;
}

std::optional<TerrainView> Service::view(uint64_t planet,uint32_t id)const{
    const auto it=regions_.find({planet,id});
    if(it==regions_.end())return {};
    return it->second;
}

std::vector<TerrainView> Service::regions(uint64_t planet)const{
    std::vector<TerrainView> result;
    for(auto it=regions_.lower_bound({planet,0});it!=regions_.end()&&it->first.first==planet;++it)
        result.push_back(it->second);
    return result;
}

std::optional<Plan> Service::plan_terraform(uint64_t planet,uint32_t id,const Edits& edits,
                                            uint64_t revision,const AccessDecision& permit)const{
    const auto it=regions_.find({planet,id});
    if(it==regions_.end()||it->second.revision!=revision||revision>=UINT64_MAX-1||
       !permit.allowed||permit.request.planet!=planet||permit.request.action!=community::property::Action::terraform||
       (edits.terrain.empty()&&edits.water.empty()))return {};
    const auto& before=it->second;
    Plan plan{permit,edits,before,before,0,false,{}};
    auto& after=plan.after;
    ++after.revision;
    if(!edits.terrain.empty()){
        terrain::Terrain land;
        if(!land.restore(grid(before))||!land.apply(edits.terrain))return {};
        auto result=land.capture();
        after.heights_cm=std::move(result.heights);
        after.cavities=std::move(result.cavities);
    }

    water::Water lake;
    if(!lake.restore(basin(after)))return {};
    const auto step=lake.step(1,edits.water);
    if(!step)return {};
    plan.downstream_risk=std::ranges::any_of(step->flow_m3_s,[](double flow){return flow!=0;});
    int64_t fill=0;
    for(uint32_t i=0;i<count;++i){
        after.volumes_m3[i]=step->regions[i].volume_m3;
        const auto delta=solid_height(after,i)-solid_height(before,i);
        fill+=delta;
        if(delta||before.heights_cm[i]!=after.heights_cm[i]||before.volumes_m3[i]!=after.volumes_m3[i])
            plan.impacts.push_back(i);
    }
    if(plan.impacts.empty()||fill>int64_t{INT32_MAX}*100)return {};
    plan.materials=static_cast<int32_t>(std::max<int64_t>(0,fill+99)/100);
    return plan;
}

bool Service::commit(const Plan& plan,const AccessDecision& permit){
    if(permit!=plan.permit)return false;
    const auto& before=plan.before;
    auto checked=plan_terraform(before.planet,before.region_id,plan.edits,before.revision,permit);
    if(!checked||checked->before!=before||checked->after!=plan.after||checked->materials!=plan.materials||
       checked->impacts!=plan.impacts||checked->downstream_risk!=plan.downstream_risk||
       (checked->downstream_risk&&!plan.edits.accept_downstream))return false;
    regions_.at({before.planet,before.region_id})=std::move(checked->after);
    return true;
}

bool Service::valid_for(const WorldDirectory& world)const{
    for(const auto& [key,block]:regions_)if(!world.planets().contains(block.planet))return false;
    return true;
}

void Service::forget_planet(uint64_t planet){
    regions_.erase(regions_.lower_bound({planet,0}),regions_.upper_bound({planet,UINT32_MAX}));
}

YAML::Node Service::save()const{
    YAML::Node result(YAML::NodeType::Sequence);
    for(const auto& [key,block]:regions_){
        YAML::Node row;
        row["planet"]=block.planet;
        row["region_id"]=block.region_id;
        row["revision"]=block.revision;
        row["heights_cm"]=block.heights_cm;
        row["volumes_m3"]=block.volumes_m3;
        YAML::Node holes(YAML::NodeType::Sequence);
        for(const auto& [point,intervals]:block.cavities){
            YAML::Node entry;
            entry["cell"]=point.y*columns+point.x;
            for(const auto& hole:intervals)entry["intervals_cm"].push_back(std::pair{hole.floor,hole.ceiling});
            holes.push_back(entry);
        }
        row["cavities"]=holes;
        result.push_back(row);
    }
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    if(!snapshot.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:snapshot){
            if(!row.IsMap()||row.size()!=6||!row["cavities"].IsSequence())return false;
            TerrainView block;
            block.planet=row["planet"].as<uint64_t>();
            block.region_id=row["region_id"].as<uint32_t>();
            block.revision=row["revision"].as<uint64_t>();
            block.heights_cm=row["heights_cm"].as<std::vector<int32_t>>();
            block.volumes_m3=row["volumes_m3"].as<std::vector<double>>();
            for(const auto& entry:row["cavities"]){
                if(!entry.IsMap()||entry.size()!=2||!entry["intervals_cm"].IsSequence())return false;
                const auto cell=entry["cell"].as<uint32_t>();
                auto [it,added]=block.cavities.try_emplace(terrain::Point{cell%columns,cell/columns});
                if(!added)return false;
                for(const auto& pair:entry["intervals_cm"]){
                    const auto [floor,ceiling]=pair.as<std::pair<int32_t,int32_t>>();
                    it->second.push_back({floor,ceiling});
                }
            }
            const auto key=std::pair{block.planet,block.region_id};
            if(!valid(block)||!candidate.regions_.emplace(key,std::move(block)).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::industry::terraforming
