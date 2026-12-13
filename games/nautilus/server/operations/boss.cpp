#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/sphere.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace nautilus::lan {
namespace {
using Event=WorldServices::Event;
using Outcome=WorldServices::Outcome;

std::string contribution(const Event& run,uint64_t player){
    const auto found=run.credit.find(player);
    return "我的贡献 "+std::to_string(found==run.credit.end()?0:found->second)+" 点";
}

void settlement(Operations& out,const WorldServices& services,const Event& run,uint64_t player){
    const auto name="第 "+std::to_string(run.round)+" 轮 · ";
    const auto credit=contribution(run,player);
    if(run.outcome!=Outcome::defeated){
        out.push_back({"公开首领",name+(run.outcome==Outcome::escaped?"首领逃脱":"挑战超时"),
            credit+"，本轮未击败首领，无奖励。",{},false,{}});
        return;
    }
    const auto winners=services.winners(run.event_id,run.round);
    if(std::ranges::find(winners,player)==winners.end()){
        out.push_back({"公开首领",name+"首领已击败",credit+"，未达到本轮领奖条件。",{},false,{}});
        return;
    }
    const auto reward=credit+"，奖励 "+std::to_string(run.credit.at(player))+" 金币。";
    if(run.claimed.contains(player)){
        out.push_back({"公开首领",name+"首领奖励已领取",reward,{},false,{}});
    }else out.push_back({"公开首领",name+"领取首领奖励","首领已击败。"+reward,
        {351,run.event_id,run.round>>32,run.round&UINT32_MAX},false,
        [id=run.event_id,round=run.round](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().claim_event(who,id,round);
        }});
}

void locate(Operations& out,const SurfaceScene& scene,const Event& run,uint64_t session){
    // 只指向本轮派驻的实体，同种外观的其他 NPC 不作为事件目标。
    const auto ids=scene.npc_entities({business::civilization::npc::Duty::boss,run.event_id,run.round});
    if(ids.empty())return;
    std::vector<nautilus_actor> actors(scene.actor_count());
    scene.read_actors(actors);
    const auto target=std::ranges::find(actors,ids.front(),&nautilus_actor::id);
    if(target==actors.end())return;
    const auto p=target->p;
    std::ostringstream text;
    text<<"生命 "<<target->hp<<" / "<<target->max_health<<"\n";
    if(const auto motion=scene.player_motion(session)){
        auto pose=motion->pose;
        const auto direction=toward(pose.p,p);
        const auto forward=dot(pose.f,direction);
        turn(pose,std::numbers::pi/2);
        const auto angle=std::atan2(dot(pose.f,direction),forward)*180/std::numbers::pi;
        text<<std::fixed<<std::setprecision(1)<<"距离 "<<angular(pose.p,p)*scene.radius()<<" 米，"
            <<"相对角色朝向偏"<<(angle<0?"左":"右")<<std::abs(angle)<<"°\n";
    }
    text<<std::fixed<<std::setprecision(5)<<"地表方向 ("<<p.x<<", "<<p.y<<", "<<p.z<<")\n"
        <<"靠近并锁定首领，命中造成伤害后计入个人贡献。";
    out.push_back({"公开首领","首领 #"+std::to_string(target->id),text.str(),{},false,{}});
}
}

void boss_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto run=services.current_event();
    if(!run)return;
    // 超时会在同一世界步切到新一轮。保留上一轮结果，允许跨轮查看和补领。
    if(run->round>1){
        const auto previous=services.event(run->event_id,run->round-1);
        if(previous&&previous->credit.contains(b.player_id))settlement(out,services,*previous,b.player_id);
    }
    if(run->outcome!=Outcome::ongoing)return settlement(out,services,*run,b.player_id);
    const auto now=services.event_tick();
    const auto seconds=[now](uint64_t tick){return std::to_string((tick-now+simulation_hz-1)/simulation_hz)+" 秒";};
    constexpr const char* stages[]={"等待","追踪","集结","挑战","应变"};
    const auto planet="星球 "+std::to_string(run->planet);
    const auto challenge=run->starts_at+2*run->phase_ticks;
    auto text=planet+" · "+contribution(*run,b.player_id)+"\n";
    if(now<challenge)text+="距挑战阶段 "+seconds(challenge)+"，";
    text+="距结束 "+seconds(run->ends_at)+"。\n请选择同一地表分线与其他玩家会合。";
    out.push_back({"公开首领","第 "+std::to_string(run->round)+" 轮 · "+stages[run->phase],text,{},false,{}});

    // 按实例入场，避免按星球自动选线时将同行玩家分开。
    const auto& directory=world.directory();
    for(const auto& [id,mount]:directory.mounts()){
        if(mount.universe_id!=run->universe||mount.planet_id!=run->planet||directory.kind(id)!=SceneKind::surface)continue;
        if(b.address.instance_id==id){
            if(run->phase)locate(out,world.surface_scene(id),*run,b.session);
            continue;
        }
        const auto destination=world.destination(run->universe,0,id,b.player_id);
        if(!destination)continue;
        out.push_back({"公开首领","前往集结 · 实例 "+std::to_string(id),"独自前往"+planet+"，队友请选相同实例。",
            {350,id,run->event_id,run->round>>32,run->round&UINT32_MAX},false,
            [target=*destination](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.move_player(who,target).has_value();
            }});
    }
}
}
