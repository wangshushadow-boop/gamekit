#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <cmath>
#include <iomanip>
#include <sstream>

namespace nautilus::lan {
namespace {
using Challenge=WorldServices::Challenge;

void commissions(Operations& out,const GameHost& world,const InstanceBinding& b,const WorldServices::Membership& me){
    const auto& services=world.services();
    const auto& directory=world.directory();
    for(const auto& view:services.venues(b)){
        const auto& hall=view.venue;
        if(hall.kind!=business::civilization::city_services::Kind::quests||!hall.open||hall.fee)continue;
        if(!me.party){
            out.push_back({"副本","任务大厅 · 副本委托","先在「队伍」中组队。队长接取时会锁定本轮名单。",{},false,{}});
            return;
        }
        for(const auto& [id,mount]:directory.mounts()){
            if(mount.universe_id!=b.address.universe_id||directory.kind(id)!=SceneKind::dungeon)continue;
            const auto room=world.destination(mount.universe_id,0,id,b.player_id);
            if(!room)continue;
            const auto name="副本 "+std::to_string(id);
            if(const auto run=services.challenge_assignment(b,*room)){
                const auto status=run->completed?(run->claimed?"已领奖":"待领奖"):"已接取";
                out.push_back({"副本",name+" · "+status,"队长可在「队伍」中带队前往"+name+"，也可从星图进入该实例。",{},false,{}});
            }else if(me.party==me.player){
                out.push_back({"副本","接取委托 · "+name,"锁定当前 "+std::to_string(services.party_members(me.party).size())+
                    " 人名单。全员进入该实例，依次开启机关、解除封印，每人可领一枚浆果。",
                    {320,id,hall.id>>32,hall.id&UINT32_MAX,me.revision>>32,me.revision&UINT32_MAX,
                     hall.rules_revision>>32,hall.rules_revision&UINT32_MAX},
                    true,[desk=hall.id,dungeon=*room](GameHost& host,const InstanceBinding& who,uint64_t){
                        return host.services().accept_challenge(who,desk,dungeon);
                    }});
            }else out.push_back({"副本",name+" · 暂无个人委托","请队长接取委托，或在副本内按当前名单重新开启挑战。",{},false,{}});
        }
        return;
    }
}

std::vector<uint64_t> selection(uint64_t code,const Challenge& run,uint64_t revision){
    return {code,run.instance,run.target,run.party,run.generation>>32,run.generation&UINT32_MAX,revision>>32,revision&UINT32_MAX};
}

void objective(Operations& out,const Challenge& run,Vec3 position,uint64_t revision){
    const auto goal=run.target_position();
    const auto delta=sub(goal,position);
    const auto squared=dot(delta,delta);
    const std::string name=run.cleared?"封印核心":goal.x<0?"左机关":"右机关";
    std::ostringstream text;
    text<<std::fixed<<std::setprecision(2)
        <<"目标坐标 ("<<goal.x<<", "<<goal.y<<", "<<goal.z<<") 米\n"
        <<"当前坐标 ("<<position.x<<", "<<position.y<<", "<<position.z<<") 米\n"
        <<"距离 "<<std::sqrt(squared)<<" 米，进入 "<<Challenge::reach_m<<" 米内可交互。\n"
        <<"关闭业务中心后移动。左右改变 X，前进减小 Z，后退增大 Z。";
    if(squared>Challenge::reach_m*Challenge::reach_m){
        out.push_back({"副本","前往"+name,text.str(),{},false,{},goal});
        return;
    }
    out.push_back({"副本",run.cleared?"解除封印":"开启"+name,text.str(),selection(321,run,revision),false,
        [generation=run.generation,target=run.target](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().interact_challenge(who,generation,target);
        },goal});
}
}

void dungeon_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto kind=world.directory().kind(b.address.instance_id);
    if(kind!=SceneKind::interior&&kind!=SceneKind::dungeon)return;
    const auto& services=world.services();
    const auto me=services.membership(b.player_id);
    if(!me)return;
    if(kind==SceneKind::interior)return commissions(out,world,b,*me);
    const auto run=services.challenge_assignment(b,b.address);
    if(!run){
        out.push_back({"副本","未参加本轮挑战","在黑洞主城组队，请队长接取此实例的委托。新队员需等待下一轮。",{},false,{}});
        return;
    }
    const auto progress="副本 "+std::to_string(run->instance)+" · 第 "+std::to_string(run->generation)+
        " 轮 · 进度 "+std::to_string(run->cleared)+"/2";
    const bool together=services.enter_challenge(b).has_value();
    if(run->completed){
        if(run->claimed)out.push_back({"副本","本轮奖励已领取",progress+"\n已获得一枚浆果。",{},false,{}});
        else out.push_back({"副本","领取个人奖励",progress+"\n领取一枚浆果。背包已满时可腾出空间后重试。",
            selection(322,*run,me->revision),false,[generation=run->generation](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().claim_challenge(who,generation);
            }});
    }else if(!together||!run->roster_matches){
        out.push_back({"副本",progress,run->roster_matches?"等待全员进入本实例。":"名单已改变。请恢复原队伍或由队长重新开启挑战。",{},false,{}});
    }else{
        const auto location=world.character_location(b.character_id);
        if(location)objective(out,*run,std::get<CartesianPose>(location->placement).position,me->revision);
        out.push_back({"副本",progress,"本队共享进度。任一队员均可开启机关或解除封印。",{},false,{}});
    }
    if(together&&run->can_reset&&me->party==me->player&&(run->completed||!run->roster_matches))
        out.push_back({"副本","重新开启挑战",progress+"\n清空本轮进度，按当前队伍名单开始下一轮。",
            selection(323,*run,me->revision),true,[generation=run->generation](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().reset_challenge(who,generation);
            }});
}
}
