#include "nautilus/business/industry/production.hpp"
#include "nautilus/business/industry/supply_networks.hpp"
#include "nautilus/business/civilization/population.hpp"
#include "nautilus/business/civilization/research.hpp"
#include <set>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::industry::production {
namespace core=gamekit::production;
namespace {
constexpr uint64_t max_time=253402300799999ULL;

bool active(const JobView& line){
    return !line.jobs.empty()&&line.jobs.back().ready_at_ms()>line.work_ms;
}
}

bool enqueue(core::ProductionQueue& queue,const IndustryConfig& config,const ProductionDefinition& def,
             uint32_t level,uint64_t job,uint64_t initiator,uint64_t now){
    // 等级倍率冻结在计划内，全局倍率由队列单独维护，后续调速不会重复乘算。
    const auto plan=core::make_plan(config.construction.recipes.at(def.recipe),1,def.speed(level));
    if(!plan)return false;
    const auto change=queue.prepare_start(job,plan.value,now,def.capacity(level),initiator);
    return change&&queue.commit(change.value)==core::Error::none&&
           queue.apply_config(job,now,config.production)==core::Error::none&&queue.jobs().back().ready_at_ms()<=max_time;
}

std::optional<core::ProductionJob> Service::start(uint64_t facility,uint64_t character,uint64_t now,
    const construction::Service& buildings,const IndustryConfig& config,const civilization::research::Service& research,
    uint64_t project,uint64_t technology){
    const auto site=buildings.view(facility);
    if(!site||!character||now>max_time||next_id_>=UINT64_MAX-1||
       ((project||technology)&&!research.allows(project,technology,character)))return {};
    const auto* def=config.construction.building(site->kind);
    if(!def||!def->production||site->level>def->max_level)return {};
    auto state=view(facility).value_or(JobView{});
    if(now<state.now_ms)return {};
    // 若新作业有可能早于当前时刻开工，须先由宿主结算前一周期。
    if(active(state)){
        if(now-state.now_ms>state.jobs.back().remaining_ms(state.work_ms))return {};
    }else state.now_ms=now;
    core::ProductionQueue queue;
    if(!queue.restore({next_id_-1,state.jobs},def->production->capacity(site->level))||
       !enqueue(queue,config,*def->production,site->level,next_id_,character,state.work_ms))return {};
    state.jobs=queue.capture().jobs;
    lines_[facility]={site->planet,std::move(state)};
    ++next_id_;
    return queue.jobs().back();
}

std::optional<std::vector<core::Ingredient>> Service::finish(uint64_t facility,uint64_t character,
    uint64_t job,uint64_t revision,bool cancel){
    const auto it=lines_.find(facility);
    if(it==lines_.end())return {};
    auto& state=it->second.state;
    core::ProductionQueue queue;
    if(!queue.restore({next_id_-1,state.jobs},state.jobs.size()))return {};
    const auto change=cancel?queue.prepare_cancel(job,revision,state.work_ms):queue.prepare_claim(job,revision,state.work_ms);
    if(!change||change.value.job().initiator!=character||queue.commit(change.value)!=core::Error::none)return {};
    const auto items=change.value.items();
    state.jobs=queue.capture().jobs;
    if(!active(state))state.block=Block::none;
    return std::vector<core::Ingredient>(items.begin(),items.end());
}

bool Service::advance(uint64_t facility,uint64_t period,uint64_t now,const construction::Service& buildings,
    const civilization::population::Service& city,const supply_networks::Service& networks){
    const auto it=lines_.find(facility);
    const auto site=buildings.view(facility);
    if(it==lines_.end()||!site||it->second.planet!=site->planet)return false;
    auto& state=it->second.state;
    if(!active(state)||state.period>=period||period==UINT64_MAX||state.now_ms>=now||now>max_time)return false;
    const auto supply=networks.view(facility);
    if(!city.workforce(facility,period))state.block=Block::workforce;
    else if(!supply||supply->period!=period||!supply->available.energy)state.block=Block::power;
    else if(!supply->available.freight)state.block=Block::freight;
    else{
        state.block=Block::none;
        state.work_ms+=std::min(now-state.now_ms,state.jobs.back().remaining_ms(state.work_ms));
    }
    // 停工期也移动结算边界，补算不再把这段时间计入工时。
    state.period=period;
    state.now_ms=now;
    return true;
}

bool Service::idle_until(uint64_t facility,uint64_t now){
    const auto it=lines_.find(facility);
    if(it==lines_.end()||now>max_time||now<it->second.state.now_ms)return false;
    it->second.state.now_ms=now;
    return true;
}

std::optional<JobView> Service::view(uint64_t facility)const{
    const auto it=lines_.find(facility);
    if(it==lines_.end())return {};
    return it->second.state;
}

bool Service::occupied(uint64_t facility)const{
    const auto it=lines_.find(facility);
    return it!=lines_.end()&&!it->second.state.jobs.empty();
}

bool Service::references(uint64_t character)const{
    for(const auto& [id,line]:lines_)
        for(const auto& job:line.state.jobs)if(job.initiator==character)return true;
    return false;
}

void Service::forget_planet(uint64_t planet){
    std::erase_if(lines_,[&](const auto& pair){return pair.second.planet==planet;});
}

bool Service::valid_for(const construction::Service& buildings,const IndustryConfig& config,
                        const std::function<bool(uint64_t)>& valid_character)const{
    for(const auto& [id,line]:lines_){
        const auto site=buildings.view(id);
        if(!site||site->planet!=line.planet)return false;
        const auto* def=config.construction.building(site->kind);
        if(!def||!def->production||site->level>def->max_level||
           line.state.jobs.size()>def->production->capacity(site->level))return false;
        const auto& recipe=config.construction.recipes.at(def->production->recipe);
        for(const auto& job:line.state.jobs){
            const auto& plan=job.plan;
            // 已排产作业按入队时的数量结算，热更新只影响新作业。
            if(!valid_character(job.initiator)||plan.recipe_id!=recipe.id||
               plan.inputs.front().item!=recipe.inputs.front().item||plan.outputs.front().item!=recipe.outputs.front().item)
                return false;
        }
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node out,rows(YAML::NodeType::Sequence);
    out["next_id"]=next_id_;
    for(const auto& [id,line]:lines_){
        YAML::Node row,jobs(YAML::NodeType::Sequence);
        const auto& state=line.state;
        row["facility"]=id;
        row["planet"]=line.planet;
        row["period"]=state.period;
        row["now_ms"]=state.now_ms;
        row["work_ms"]=state.work_ms;
        row["block"]=uint32_t(state.block);
        for(const auto& j:state.jobs){
            YAML::Node job;
            job["id"]=j.job_id;
            job["initiator"]=j.initiator;
            job["revision"]=j.revision;
            job["started_at_ms"]=j.started_at_ms;
            job["speed"]=j.config.speed;
            job["duration_ms"]=j.plan.duration_ms;
            job["recipe"]=j.plan.recipe_id;
            job["input"]=j.plan.inputs.front().item;
            job["input_count"]=j.plan.inputs.front().quantity;
            job["output"]=j.plan.outputs.front().item;
            job["output_count"]=j.plan.outputs.front().quantity;
            jobs.push_back(job);
        }
        row["jobs"]=jobs;
        rows.push_back(row);
    }
    out["lines"]=rows;
    return out;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    std::set<uint64_t> seen;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=2||!snapshot["lines"].IsSequence())return false;
        candidate.next_id_=snapshot["next_id"].as<uint64_t>();
        if(!candidate.next_id_||candidate.next_id_==UINT64_MAX)return false;
        for(const auto& row:snapshot["lines"]){
            if(!row.IsMap()||row.size()!=7||!row["jobs"].IsSequence()||row["jobs"].size()>128)return false;
            const auto facility=row["facility"].as<uint64_t>(),planet=row["planet"].as<uint64_t>();
            if(!facility||!planet||candidate.lines_.contains(facility))return false;
            JobView state{row["period"].as<uint64_t>(),row["now_ms"].as<uint64_t>(),row["work_ms"].as<uint64_t>(),
                          Block(row["block"].as<uint32_t>()),{}};
            if(state.block>Block::freight||state.now_ms>max_time||state.work_ms>state.now_ms||
               state.period==UINT64_MAX||(state.period&&!state.now_ms)||
               (!state.period&&(state.work_ms||state.block!=Block::none)))return false;
            for(const auto& job:row["jobs"]){
                if(!job.IsMap()||job.size()!=11)return false;
                auto& j=state.jobs.emplace_back();
                j.job_id=job["id"].as<uint64_t>();
                j.initiator=job["initiator"].as<uint64_t>();
                j.revision=job["revision"].as<uint64_t>();
                j.started_at_ms=job["started_at_ms"].as<uint64_t>();
                j.config.speed=job["speed"].as<double>();
                j.plan.duration_ms=job["duration_ms"].as<uint64_t>();
                j.plan.recipe_id=job["recipe"].as<std::string>();
                j.plan.inputs={{job["input"].as<std::string>(),job["input_count"].as<uint32_t>()}};
                j.plan.outputs={{job["output"].as<std::string>(),job["output_count"].as<uint32_t>()}};
                if(!j.initiator||!seen.insert(j.job_id).second||j.config.speed<0.01||j.config.speed>1000||
                   j.plan.duration_ms>31536000000ULL||j.plan.recipe_id.size()>=64)return false;
            }
            core::ProductionQueue queue;
            if(!queue.restore({candidate.next_id_-1,state.jobs},128)||
               (!state.jobs.empty()&&(state.jobs.front().started_at_ms>state.work_ms||state.jobs.back().ready_at_ms()>max_time))||
               (!active(state)&&state.block!=Block::none))return false;
            candidate.lines_.emplace(facility,Line{planet,std::move(state)});
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::industry::production
