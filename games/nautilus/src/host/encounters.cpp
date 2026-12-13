#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus {
namespace {
// 自动排期使用独立的活动编号，临时活动与不同轮次不会互相覆盖。
constexpr uint64_t galaxy_event=1000;
}

std::optional<WorldServices::Event> WorldServices::schedule_event(const EventPlan& plan){
    if(plan.event_id==galaxy_event)return {};
    return world_events_.schedule(host_.directory_,plan);
}
std::optional<WorldServices::Event> WorldServices::event(uint64_t id,uint64_t round)const{
    return world_events_.view(id,round);
}
bool WorldServices::contribute(const InstanceBinding& who,uint64_t id,uint64_t round,uint64_t fact,
                               Contribution kind,uint64_t amount){
    if(id==galaxy_event||!host_.writable_character(who))return false;
    const auto active=event(id,round);
    const auto& mount=host_.directory_.mounts().at(who.address.instance_id);
    if(!active||mount.planet_id!=active->planet||mount.universe_id!=active->universe)return false;
    return world_events_.record_contribution(id,round,fact,who.player_id,kind,amount);
}
bool WorldServices::finish_event(uint64_t id,uint64_t round,Outcome outcome){
    return id!=galaxy_event&&world_events_.finish(id,round,outcome);
}
std::vector<uint64_t> WorldServices::winners(uint64_t id,uint64_t round)const{
    return world_events_.winners(id,round);
}

std::optional<WorldServices::Event> WorldServices::current_event()const{
    return world_events_.latest(galaxy_event);
}
void WorldServices::schedule_boss(){
    const auto previous=current_event();
    if(previous&&(previous->outcome==Outcome::ongoing||previous->ends_at>host_.tick_))return;
    const auto& config=host_.rules_.config();
    // 已结束的轮次留到原定结束时间再开启下一轮，避免立刻重复刷新。
    world_events_.schedule(host_.directory_,{galaxy_event,config.universe_id,config.seed,
        config.boss_delay_ticks,config.boss_phase_ticks,config.minimum_credit});
}

void WorldServices::collect_encounters(InstanceAddress at){
    auto& scene=host_.surface_scene(at.instance_id);
    for(const auto& hit:scene.combat_system_.take_hits()){
        if(!hit.event){
            if(hit.lethal&&hit.opponent)settle_defeat(at,hit.player,hit.opponent,hit.response);
            continue;
        }
        const auto run=event(hit.event,hit.round);
        if(!run||!run->phase||run->planet!=scene.planet_id()||run->universe!=at.universe_id)continue;
        const auto player=host_.online_.find(hit.player);
        if(player==host_.online_.end()||player->second.address!=at)continue;
        // 只在实际伤害结算后消费一次。序号取持久化贡献的下一个位置，不依赖瞬时表现事件编号。
        const auto found=run->credit.find(hit.player);
        const auto prior=found==run->credit.end()?0:found->second;
        const auto points=static_cast<uint64_t>(std::clamp(hit.damage,1.f,1.e9f));
        if(world_events_.record_contribution(hit.event,hit.round,prior+1,hit.player,Contribution::combat,points))
            ++checkpoint_revision_;
        if(hit.lethal&&world_events_.finish(hit.event,hit.round,Outcome::defeated))++checkpoint_revision_;
    }
    using Duty=business::civilization::npc::Duty;
    const auto existing=scene.npc_orders();
    const auto events=world_events_.boss_tasks();
    const bool departed=std::ranges::any_of(existing,[&](const auto& task){
        if(task.duty!=Duty::boss)return false;
        const auto run=event(task.id,task.round);
        // 场景也可独立派驻 NPC。只回收本宿主确实登记且已经结束的活动。
        return run&&!run->phase;
    });
    const bool arrived=std::ranges::any_of(events,[&](const auto& run){
        if(run.planet!=scene.planet_id()||run.universe!=at.universe_id)return false;
        return std::ranges::none_of(existing,[&](const auto& task){
            return task.duty==Duty::boss&&task.id==run.event_id&&task.round==run.round;
        });
    });
    // 岗位以人口服务为准。地表暂时无法容纳 NPC 时，后续帧只补派驻，不重复扣口粮。
    const auto town=settlement(scene.planet_id());
    const bool understaffed=town&&std::ranges::any_of(town->assignments,[&](const auto& job){
        return std::ranges::none_of(existing,[&](const auto& task){
            return task.duty==Duty::work&&task.id==job.resident&&task.round==town->period&&task.target==job.facility;
        });
    });
    const bool dispatch=std::ranges::any_of(law_enforcement_.due(),[&](const auto& alarm){
        const auto battle=warfare_.active_for(alarm.attacker);
        return battle&&battle->landed&&battle->target.instance==at.instance_id&&battle->response_id==alarm.response_id;
    });
    const bool recall=std::ranges::any_of(existing,[&](const auto& task){
        if(task.duty!=Duty::reinforcement)return false;
        const auto alarm=law_enforcement_.incident_view(task.id);
        return alarm&&alarm->status>=business::community::law_enforcement::Status::closed;
    });
    if(arrived||departed||understaffed||dispatch||recall)deploy(at);
}
}
