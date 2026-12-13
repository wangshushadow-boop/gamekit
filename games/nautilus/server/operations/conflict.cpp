#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
using std::to_string;
using Contest=WorldServices::Contest;
using Target=WorldServices::Target;
// 与建造菜单共用北极以南的第一块地。分线只决定战场，同一地块共享轮次和控制权。
constexpr uint64_t post=NAUTILUS_TERRAIN_WIDTH+1;

void protection(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto now=services.event_tick();
    const auto wait=services.declaration_wait_ticks();
    const auto current=world.directory().mounts().at(b.address.instance_id).planet_id;
    for(const auto& [planet,owner]:world.directory().owners()){
        const bool mine=owner==b.player_id;
        if(!mine&&planet!=current)continue;
        const auto declaration=services.declaration(planet);
        const bool active=declaration&&declaration->active(now);
        const auto label="星球 "+to_string(planet);
        std::string detail=active?"安全声明生效中。":"基础警务保护中。";
        detail+="声明生效期间，本星免受玩家进攻，星主也不能进攻其他有主星球。经营授权不变。";
        if(declaration&&declaration->effective_at>now){
            const auto remaining=to_string(declaration->effective_at-now);
            out.push_back({"安全声明",(active?"等待撤销 · ":"等待发布 · ")+label,
                detail+"\n剩余 "+remaining+" 步，等待期间不能重复提交。",{},false,{}});
            continue;
        }
        if(!mine||(!active&&services.in_combat(owner))){
            if(mine)detail+="\n交战期间不能发布声明。";
            out.push_back({"安全声明",label,detail,{},false,{}});
            continue;
        }
        const auto version=services.access(owner,planet,WorldServices::Action::land);
        const uint64_t code=active?751:750;
        detail+=wait?"\n确认后等待 "+to_string(wait)+" 步生效。":"\n确认后立即生效。";
        out.push_back({"安全声明",(active?"撤销安全声明 · ":"发布安全声明 · ")+label,detail,
            {code,planet,wait,version.revision>>32,version.revision&UINT32_MAX,
             version.directory_revision>>32,version.directory_revision&UINT32_MAX},true,
            [planet,active](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().safety(who,planet,!active);
            }});
    }
}

std::string location(Target t){
    return "星球 "+to_string(t.planet)+" · 据点 "+to_string(t.post)+" · 分线 "+to_string(t.instance);
}

std::string side(uint64_t player,uint64_t party,uint64_t guild){
    if(party)return "小队 "+to_string(party);
    if(guild)return "公会 "+to_string(guild);
    return "个人 "+to_string(player);
}

void report(Operations& out,const Contest& battle){
    auto title="第 "+to_string(battle.target.round)+" 轮 · ";
    auto detail=location(battle.target);
    if(battle.control){
        const auto& winner=*std::ranges::find(battle.participants,battle.winner,
            &business::community::warfare::Participant::player);
        title+="控制方 · "+side(winner.player,winner.party,battle.control->guild);
        detail+="\n星球仍为无主，私人建筑、仓库和取用权限不变。";
    }else{
        title+="争夺中";
        detail+="\n在原分线靠近并锁定对手，击败所有敌方参战者即可夺点。";
    }
    for(const auto& member:battle.participants)
        detail+="\n玩家 "+to_string(member.player)+" · "+side(member.player,member.party,member.guild);
    for(const auto& loss:battle.losses)
        detail+="\n玩家 "+to_string(loss.actor)+" 击败玩家 "+to_string(loss.defeated);
    out.push_back({"据点争夺",title,detail,{},false,{}});
}

void challenge(Operations& out,const GameHost& world,const InstanceBinding& b,Target target){
    const auto& services=world.services();
    std::map<std::string,std::vector<InstanceBinding>> sides;
    std::string own;
    uint64_t revision=0;
    for(const auto& [id,who]:world.online_players()){
        if(who.address!=b.address||services.aboard(who.character_id)||services.in_combat(id)||
           world.capture_character(who.character_id).hp<=0)continue;
        const auto member=services.membership(id);
        if(!member)continue;
        const auto name=side(id,member->party,member->guild);
        if(id==b.player_id){own=name;revision=member->revision;}
        sides[name].push_back(who);
    }
    auto detail=location(target)+"\n参战阵营锁定至本轮结束。仅争夺据点控制权，不转移星球产权和私人财物。";
    if(own.empty()||sides.size()<2){
        out.push_back({"据点争夺","等待开战",detail+"\n至少两个阵营在同一分线下船，复活并结束其他战局后可开战。",{},false,{}});
        return;
    }
    // 只列同场两方的实际参战名单。换人、换线、重连或重新组队后，旧确认失效。
    unsigned offered=0;
    for(const auto& [rival,opponents]:sides){
        if(rival==own)continue;
        auto participants=sides.at(own);
        participants.insert(participants.end(),opponents.begin(),opponents.end());
        auto roster=own+" 对 "+rival+"\n我方";
        auto version="/"+to_string(revision);
        for(const auto& who:participants){
            if(who==opponents.front())roster+="\n敌方";
            roster+=" · 玩家 "+to_string(who.player_id);
            version+="/"+to_string(who.generation);
        }
        const uint64_t key=std::hash<std::string>{}(roster+version);
        out.push_back({"据点争夺","发起第 "+to_string(target.round)+" 轮 · 对阵"+rival,
            detail+"\n"+roster,{752,target.planet,target.post,target.instance,target.round>>32,
            target.round&UINT32_MAX,key>>32,key&UINT32_MAX},true,
            [target,participants](GameHost& host,const InstanceBinding&,uint64_t){
                return host.services().open_contest(target,participants);
            }});
        if(++offered==4)break;
    }
}
}

void conflict_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    protection(out,world,b);
    const auto& services=world.services();
    const auto instance=b.address.instance_id;
    if(const auto battle=services.active_contest(b.player_id)){
        if(battle->response_id)return;
        report(out,*battle);
        const auto t=battle->target;
        if(instance!=t.instance){
            const auto dest=world.destination(b.address.universe_id,0,t.instance,b.player_id);
            if(dest)out.push_back({"据点争夺","返回争夺分线",location(t),
                {753,t.planet,t.post,t.instance,t.round>>32,t.round&UINT32_MAX},false,
                [to=*dest](GameHost& host,const InstanceBinding& who,uint64_t){
                    return host.move_player(who,to).has_value();
                }});
        }
        return;
    }
    const auto& directory=world.directory();
    if(directory.kind(instance)!=SceneKind::surface)return;
    const auto planet=directory.mounts().at(instance).planet_id;
    if(!planet||directory.owner(planet)||!directory.planets().at(planet).public_access)return;
    const auto battle=services.contest(planet,post);
    if(battle){
        report(out,*battle);
        if(!battle->control||battle->target.round==UINT64_MAX)return;
    }
    challenge(out,world,b,{planet,post,battle?battle->target.round+1:1,instance});
}
}
