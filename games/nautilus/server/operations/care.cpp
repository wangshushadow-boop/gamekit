#include "catalog.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
using std::to_string;
using Action=WorldServices::Action;
using Term=business::civilization::offline::Delegation;
constexpr auto production=WorldServices::CareAction::production;
constexpr uint64_t hour_ms=60*60*1000;

void assign(Operations& out,const WorldServices& services,const InstanceBinding& b,
            uint64_t planet,const std::vector<Term>& terms,uint64_t now){
    // 已委托者即使失去登陆、建设权限，也应能被星主解除委托。
    for(const auto& term:terms){
        const auto expires=term.expires_ms;
        out.push_back({"生产代管","解除委托 · 玩家 "+to_string(term.agent),
            "剩余 "+to_string((expires-now+59999)/60000)+" 分钟。解除后保留已有的登陆和建设权限。",
            {601,planet,term.agent,expires>>32,expires&UINT32_MAX},true,
            [planet,agent=term.agent](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().authorize_care(who,planet,agent,production,0);
            }});
    }
    for(auto agent:services.delegates(b,planet)){
        if(std::ranges::find(terms,agent,&Term::agent)!=terms.end())continue;
        const auto build=services.access(agent,planet,Action::build);
        if(!build.allowed||!services.access(agent,planet,Action::land).allowed)continue;
        out.push_back({"生产代管","委托生产 · 玩家 "+to_string(agent),
            "从确认起按世界时钟生效 1 小时。仅在你离线时允许对方在本星结算已排好的班次，无法代领成品。",
            {600,planet,agent,build.revision>>32,build.revision&UINT32_MAX,
             build.directory_revision>>32,build.directory_revision&UINT32_MAX},true,
            [planet,agent](GameHost& host,const InstanceBinding& who,uint64_t){
                auto& live=host.services();
                return live.authorize_care(who,planet,agent,production,live.event_tick()*simulation_step_ms+hour_ms);
            }});
    }
}

void shifts(Operations& out,const WorldServices& services,const Term& term,uint64_t owner,uint64_t now){
    const auto town=services.settlement(term.planet);
    if(!town)return;
    const auto period=town->period;
    for(const auto& job:town->assignments){
        const auto id=job.facility;
        const auto site=services.building(id);
        if(!site||site->owner!=owner||site->planet!=term.planet)continue;
        const auto supply=services.supply(id);
        if(!supply||supply->period!=period||!supply->available.energy||!supply->available.freight)continue;
        const auto line=services.jobs(id);
        if(!line||line->period>=period||line->jobs.empty())continue;
        const auto& last=line->jobs.back();
        const auto left=last.remaining_ms(line->work_ms);
        if(!left)continue;
        const auto name="设施 #"+to_string(id)+" · 第 "+to_string(period)+" 班";
        const auto elapsed=now>line->now_ms?now-line->now_ms:0;
        // 与星主在线结算一样等到整班完工，避免提前核销本班配额。
        if(elapsed<left){
            out.push_back({"生产代管",name,"还需 "+to_string((left-elapsed+999)/1000)+" 秒。",{},false,{}});
            continue;
        }
        const auto expires=term.expires_ms;
        out.push_back({"生产代管","代管结算 · "+name,
            "核销本班已分配的电力和运力各 1 单位。成品保留给发起人领取。",
            {602,term.planet,id,period,last.job_id,last.revision,expires>>32,expires&UINT32_MAX},true,
            [id,period](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().manage_job(who,id,period);
            }});
    }
}
}

void care_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& directory=world.directory();
    const auto instance=b.address.instance_id;
    if(directory.kind(instance)!=SceneKind::surface)return;
    const auto planet=directory.mounts().at(instance).planet_id;
    const auto owner=directory.owner(planet);
    if(!owner)return;
    const auto& services=world.services();
    const auto now=services.event_tick()*simulation_step_ms;
    const auto terms=services.production_care(b);
    if(b.player_id==owner){
        out.push_back({"生产代管","安排离线生产","在访客授权中授予登陆和建设权限后，可单独委托生产。",{},false,{}});
        assign(out,services,b,planet,terms,now);
        return;
    }
    if(terms.empty())return;
    const auto& term=terms.front();
    const bool online=world.online_players().contains(owner);
    const bool allowed=services.access(b.player_id,planet,Action::build,owner).allowed&&
        services.access(b.player_id,planet,Action::land).allowed;
    const auto status=!allowed?"需保留登陆和建设权限。":online?"星主在线，暂不可代管。":"星主离线，可结算已完工的班次。";
    out.push_back({"生产代管","受托生产 · 星球 "+to_string(planet),
        "剩余 "+to_string((term.expires_ms-now+999)/1000)+" 秒。"+status,{},false,{}});
    if(allowed&&!online)shifts(out,services,term,owner,now);
}
}
