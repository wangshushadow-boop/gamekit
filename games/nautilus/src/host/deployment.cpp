#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
bool WorldServices::deploy(InstanceAddress at){
    if(!host_.directory_.valid_address(at)||host_.directory_.kind(at.instance_id)!=SceneKind::surface||
       host_.instance_busy(at.instance_id)||!host_.activate_instance(at))return false;
    auto& scene=host_.surface_scene(at.instance_id);
    const auto planet=scene.planet_id();
    using Duty=business::civilization::npc::Duty;
    using Task=business::civilization::npc::Order;
    using Status=business::community::law_enforcement::Status;
    std::vector<Task> desired;
    if(const auto town=settlement(planet)){
        for(const auto& job:town->assignments){
            const auto site=building(job.facility);
            if(!site||site->planet!=planet)return false;
            desired.push_back({Duty::work,job.resident,town->period,job.facility,1,1,1,site->region_id,site->entrance});
        }
    }
    for(const auto& boss:world_events_.boss_tasks())
        if(boss.universe==at.universe_id&&boss.planet==planet)desired.push_back({Duty::boss,boss.event_id,boss.round});
    // 撤回已结案的警队及上一轮岗位。出警确认过的任务不再次创建。
    const auto previous=scene.npc_orders();
    for(const auto& task:previous){
        if(task.duty==Duty::reinforcement){
            const auto incident=law_enforcement_.incident_view(task.id);
            if(incident&&incident->status==Status::dispatched)continue;
        }else if(std::ranges::find(desired,task)!=desired.end())continue;
        if(!scene.recall_npc_order(task))return false;
        ++checkpoint_revision_;
    }
    for(const auto& task:desired){
        if(std::ranges::find(previous,task)!=previous.end())continue;
        if(!scene.issue_npc_order(task))return false;
        ++checkpoint_revision_;
    }
    for(const auto& row:law_enforcement_.due()){
        if(row.planet!=planet)continue;
        const auto battle=warfare_.active_for(row.attacker);
        if(battle&&battle->response_id==row.response_id&&
           (!battle->landed||battle->target.instance!=at.instance_id))continue;
        Task police{Duty::reinforcement,row.response_id,0,row.attacker,row.policy.count,row.policy.level,row.policy.strength};
        if(!scene.issue_npc_order(police))return false;
        if(!law_enforcement_.confirm_dispatch(row.response_id)){
            scene.recall_npc_order(police);
            return false;
        }
        ++checkpoint_revision_;
    }
    return true;
}
}
