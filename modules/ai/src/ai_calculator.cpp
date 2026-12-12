#include "gamekit/ai/ai_calculator.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
namespace gamekit::ai {
namespace {
constexpr uint32_t all_flags=AI_VISIBLE|AI_REACHABLE|AI_ALIVE|AI_HOSTILE;
bool nn(float v) noexcept{return std::isfinite(v)&&v>=0;}
bool unit(float v) noexcept{return nn(v)&&v<=1;}
bool valid(const Candidate& c) noexcept{return c.id&&nn(c.distance_m)&&nn(c.angle_deg)&&c.angle_deg<=180&&unit(c.threat)&&unit(c.priority)&&!(c.flags&~all_flags)&&!c.reserved;}
bool perceived(const Rule& r,const Candidate& c) noexcept{
    return c.distance_m<=r.radius_m&&c.angle_deg<=r.half_angle_deg&&(c.flags&r.required_flags)==r.required_flags&&!(c.flags&r.excluded_flags);
}
float score(const Rule& r,const Candidate& c) noexcept{
    if(r.targeting==AI_NEAREST)return 1.f-c.distance_m/r.radius_m;
    if(r.targeting==AI_HIGHEST_THREAT)return c.threat;
    // 归一化距离、威胁、优先级的加权平均。零权重合法且分数为零。
    const double total=double(r.distance_weight)+r.threat_weight+r.priority_weight;
    return total?static_cast<float>((r.distance_weight*(1.-double(c.distance_m)/r.radius_m)+double(r.threat_weight)*c.threat+double(r.priority_weight)*c.priority)/total):0.f;
}
Error select_valid(const Rule& r,std::span<const Candidate> candidates,TargetResult& out) noexcept{
    if(candidates.size()>UINT32_MAX)return AI_INVALID_ARGUMENT;
    TargetResult best{0,0,UINT32_MAX};
    for(std::size_t i=0;i<candidates.size();++i){
        const auto& c=candidates[i];if(!valid(c))return AI_INVALID_ARGUMENT;
        if(!perceived(r,c))continue;
        const float s=score(r,c);
        // 最近优先直接比较距离，防止归一化后两个相邻浮点数变成同分。
        const auto rank=r.targeting==AI_NEAREST?-c.distance_m:s;
        const auto previous=best.id&&r.targeting==AI_NEAREST?-candidates[best.index].distance_m:best.score;
        if(!best.id||rank>previous||(rank==previous&&c.id<best.id))
            best={c.id,s,static_cast<uint32_t>(i)};
    }
    out=best;return AI_OK;
}
// 两个入口使用相同的稳定排序规则，不依赖输入顺序。
struct Choice {
    uint32_t action=0;
    float score=0;
    bool found=false;
    void consider(uint32_t id,float value) noexcept {
        if(!found||value>score||(value==score&&id<action)){
            action=id;score=value;found=true;
        }
    }
};
bool matches(uint32_t condition,bool present,bool near) noexcept {
    switch(condition){
    case AI_TARGET_ANY:return true;
    case AI_TARGET_NONE:return !present;
    case AI_TARGET_PRESENT:return present;
    case AI_TARGET_NEAR:return present&&near;
    case AI_TARGET_FAR:return present&&!near;
    default:return false;
    }
}
Error decide_valid(const Rule& r,const DecisionInput& i,std::span<const Candidate> candidates,
                   std::span<const Behavior> behaviors,Intent& out) noexcept {
    out={};
    if(!nn(i.near_range_m)||i.candidate_offset>candidates.size()||
       i.candidate_count>candidates.size()-i.candidate_offset)return out.error=AI_INVALID_ARGUMENT;
    const auto range=candidates.subspan(i.candidate_offset,i.candidate_count);
    TargetResult target{};
    if(auto error=select_valid(r,range,target))return out.error=error;
    const bool near=target.id&&range[target.index].distance_m<=i.near_range_m;
    Choice choice;
    for(const auto& b:behaviors){
        if((i.flags&b.required_flags)==b.required_flags&&!(i.flags&b.excluded_flags)&&
           matches(b.target,target.id!=0,near))choice.consider(b.action,b.score);
    }
    out.target_id=target.id;
    out.score=target.score;
    out.action=choice.action;
    return AI_OK;
}
}
bool valid_behavior(const Behavior& b) noexcept {
    return b.action!=0&&b.target<=AI_TARGET_FAR&&!(b.required_flags&b.excluded_flags)&&std::isfinite(b.score);
}
bool valid_rule(const Rule& r) noexcept{
    return r.targeting<=AI_HIGHEST_THREAT&&nn(r.radius_m)&&r.radius_m>0&&nn(r.half_angle_deg)&&r.half_angle_deg<=180&&
        nn(r.distance_weight)&&nn(r.threat_weight)&&nn(r.priority_weight)&&
        !((r.required_flags|r.excluded_flags)&~all_flags)&&!(r.required_flags&r.excluded_flags);
}
Error calculate_perception(const Rule& r,std::span<const Candidate> candidates,std::span<uint32_t> out) noexcept{
    if(!valid_rule(r)||out.size()!=candidates.size())return AI_INVALID_ARGUMENT;
    for(const auto& c:candidates)if(!valid(c))return AI_INVALID_ARGUMENT;
    for(std::size_t i=0;i<candidates.size();++i)out[i]=perceived(r,candidates[i])?1u:0u;
    return AI_OK;
}
Error select_target(const Rule& r,std::span<const Candidate> c,TargetResult& out) noexcept{
    return valid_rule(r)?select_valid(r,c,out):AI_INVALID_ARGUMENT;
}
Error score_behavior(std::span<const UtilityTerm> terms,double& out) noexcept{
    double value=0;
    for(const auto& term:terms){
        value+=term.value*term.weight;
        if(!std::isfinite(value))return AI_INVALID_ARGUMENT;
    }
    out=value;return AI_OK;
}
Error choose_action(std::span<const ActionOption> options,uint32_t& out) noexcept{
    Choice choice;
    for(const auto& o:options){
        if(o.enabled>1||!std::isfinite(o.score)||o.reserved)return AI_INVALID_ARGUMENT;
        if(o.enabled)choice.consider(o.action,o.score);
    }
    out=choice.action;return AI_OK;
}
Error calculate_steering(const SteeringInput& i,Vec3& out) noexcept{
    if(!std::isfinite(i.direction.x)||!std::isfinite(i.direction.y)||!std::isfinite(i.direction.z)||!nn(i.speed_mps)||i.away>1)return AI_INVALID_ARGUMENT;
    const double norm=std::hypot(double(i.direction.x),double(i.direction.y),double(i.direction.z));
    const double k=norm?(i.away?-1.:1.)*i.speed_mps/norm:0.;
    out={static_cast<float>(i.direction.x*k),static_cast<float>(i.direction.y*k),static_cast<float>(i.direction.z*k)};return AI_OK;
}
Error calculate_formation(const FormationInput& i,std::span<Vec3> out) noexcept{
    if(!i.columns||!nn(i.spacing_m)||out.size()<i.count||
        double(i.spacing_m)*std::max(i.count,i.columns)>std::numeric_limits<float>::max())return AI_INVALID_ARGUMENT;
    for(uint32_t n=0;n<i.count;++n){
        const uint32_t row=n/i.columns,col=n%i.columns,used=std::min(i.columns,i.count-row*i.columns);
        out[n]={static_cast<float>((double(col)-(used-1)*.5)*i.spacing_m),0,static_cast<float>(-double(row)*i.spacing_m)};
    }
    return AI_OK;
}
Error decide(const Rule& r,const DecisionInput& i,std::span<const Candidate> c,
             std::span<const Behavior> behaviors,Intent& out) noexcept {
    if(!valid_rule(r)||!std::ranges::all_of(behaviors,valid_behavior)){
        out={};return out.error=AI_INVALID_ARGUMENT;
    }
    return decide_valid(r,i,c,behaviors,out);
}
Error decide_batch(const Rule& r,std::span<const DecisionInput> inputs,std::span<const Candidate> candidates,
                   std::span<const Behavior> behaviors,std::span<Intent> out) noexcept {
    if(!valid_rule(r)||inputs.size()!=out.size()||!std::ranges::all_of(behaviors,valid_behavior))
        return AI_INVALID_ARGUMENT;
    for(std::size_t n=0;n<inputs.size();++n)decide_valid(r,inputs[n],candidates,behaviors,out[n]);
    return AI_OK;
}
}
