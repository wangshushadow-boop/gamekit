#include "catalog.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <array>

namespace nautilus::lan {
namespace {
using std::to_string;
using Contest=WorldServices::Contest;
using Status=business::community::law_enforcement::Status;
constexpr uint64_t landing_post=1;

void patrol(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto vessel=services.patrol(b.character_id);
    const auto revision=vessel?vessel->revision:0;
    if(!vessel||!vessel->driver()){
        const auto shuttle=services.ship(WorldServices::shuttle_id);
        if(shuttle)for(auto character:shuttle->crew())if(character==b.character_id)return;
        out.push_back({"星球攻防","驾驶巡逻艇","在太空港登上单人艇。可拦截同场星主，也可能被人拦截。\n"
            "拦截即报警，双方自行确认登陆。胜负由地面战决定，星球产权保持不变。",
            {800,b.address.instance_id,revision>>32,revision&UINT32_MAX},true,
            [](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().board_patrol(who);}});
        return;
    }
    if(vessel->driver()!=b.character_id||vessel->address!=b.address)return;
    out.push_back({"星球攻防","离开巡逻艇","同一太空实例中，两名驾驶者可以在星主航线上遭遇。下艇后退出巡逻。",
        {801,revision>>32,revision&UINT32_MAX},false,
        [id=vessel->ship](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().disembark(who,id);}});
    unsigned offered=0;
    for(const auto& [planet,owner]:world.directory().owners()){
        const auto found=world.online_players().find(owner);
        if(owner==b.player_id||found==world.online_players().end()||found->second.address!=b.address||
           services.active_contest(owner)||!services.can_invade(b.player_id,planet))continue;
        const auto& defender=found->second;
        const auto other=services.patrol(defender.character_id);
        if(!other||other->driver()!=defender.character_id||other->address!=b.address)continue;
        const auto dest=world.destination(b.address.universe_id,planet,0,owner);
        if(!dest)continue;
        const auto leg=services.voyage(b,vessel->ship,*dest,vessel->ship);
        if(!leg||leg->itinerary.size()!=1)continue;
        const WorldServices::Target target{planet,landing_post,services.invasion_round(planet),dest->instance_id};
        out.push_back({"星球攻防","拦截星主 "+to_string(owner)+" · 星球 "+to_string(planet),
            "首次拦截即通知宇宙警察。星主先返航，你随后登陆。太空遭遇期间不结算舰体伤害。",
            {802,planet,owner,target.round,revision>>32,revision&UINT32_MAX,other->revision>>32,other->revision&UINT32_MAX},
            true,[target,defender](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().open_contest(target,std::array{who,defender});
            }});
        if(++offered==8)break;
    }
}

void encounter(Operations& out,const GameHost& world,const InstanceBinding& b,const Contest& battle){
    const auto& services=world.services();
    const auto report=services.incident(battle.response_id);
    if(!report)return;
    const auto& policy=report->policy;
    const bool owner=b.player_id==battle.owner;
    const auto other=world.online_players().find(owner?battle.attacker:battle.owner);
    const bool online=other!=world.online_players().end();
    const auto planet=to_string(battle.target.planet);
    const auto now=services.event_tick();
    auto detail="星球 "+planet+" · 星主 "+to_string(battle.owner)+" · 进攻方 "+to_string(battle.attacker)+
        "\n首报 "+to_string(report->first_invasion_tick)+" 步 · 增援 "+to_string(report->arrival)+" 步"+
        "\n宇宙警察 "+to_string(policy.count)+" 人 · 等级 "+to_string(policy.level)+" · 强度 "+to_string(policy.strength);
    if(now<report->arrival)detail+="\n距增援 "+to_string((report->arrival-now+simulation_hz-1)/simulation_hz)+" 秒";
    else if(report->status==Status::dispatched&&battle.landed){
        const auto& scene=world.surface_scene(battle.target.instance);
        const auto ids=scene.npc_entities({business::civilization::npc::Duty::reinforcement,report->response_id,0,
                                          battle.attacker,policy.count,policy.level,policy.strength});
        detail+="\n增援已到 · 在场警员 "+to_string(ids.size())+" 人 · 世界步 "+to_string(now);
    }else detail+=battle.landed?"\n警员即将到场":"\n增援期限已到，地面战开始后出警。";
    if(!online)detail+="\n对方已离线，可等待重连或撤离。";
    else if(battle.landed)detail+="\n锁定对手并攻击。警员击败进攻方也算星主获胜。";
    else detail+="\n星主先返航，进攻方随后登陆，双方下艇后开始地面战。";
    out.push_back({"星球攻防",std::string(battle.landed?"地面战":"太空遭遇")+" · 警情 #"+to_string(report->response_id),
        detail,{},false,{}});
    if(battle.landed&&online)return;
    const InstanceAddress dest{b.address.universe_id,battle.target.instance};
    if(!battle.landed&&online&&b.address!=dest&&(owner||other->second.address==dest)){
        const auto id=WorldServices::patrol_id(b.character_id);
        if(const auto leg=services.voyage(b,id,dest,id);leg&&leg->itinerary.size()==1){
            const auto revision=leg->ship.revision;
            out.push_back({"星球攻防",std::string(owner?"返航防守":"登陆进攻")+" · 星球 "+planet,
                "仅驾驶自己的巡逻艇登陆并下艇，沿用原报警时间。地面战期间双方在线时无法撤离。",
                {803,battle.target.planet,report->response_id,revision>>32,revision&UINT32_MAX,
                 leg->route_revision>>32,leg->route_revision&UINT32_MAX},true,
                [plan=*leg](GameHost& host,const InstanceBinding& who,uint64_t tx){
                    return host.services().sail(who,plan,0,tx);
                }});
        }
    }
    out.push_back({"星球攻防","撤离本轮攻防","结束本轮并关闭警情，无胜负或奖励。双方停留在各自当前位置。",
        {804,battle.target.planet,report->response_id,battle.landed,online},true,
        [response=report->response_id](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().withdraw_invasion(who,response);
        }});
}
}

void invasion_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    if(const auto battle=world.services().active_contest(b.player_id)){
        if(battle->response_id)encounter(out,world,b,*battle);
        return;
    }
    const auto instance=b.address.instance_id;
    if(world.directory().kind(instance)==SceneKind::space)return patrol(out,world,b);
    const auto planet=world.directory().mounts().at(instance).planet_id;
    const auto battle=world.services().contest(planet,landing_post);
    if(!battle||!battle->response_id||!battle->winner||(battle->owner!=b.player_id&&battle->attacker!=b.player_id))return;
    const auto report=world.services().incident(battle->response_id);
    if(!report||report->status!=Status::closed)return;
    out.push_back({"星球攻防",std::string(battle->winner==battle->owner?"守方获胜":"进攻方获胜")+" · 星球 "+to_string(planet),
        "警情 #"+to_string(report->response_id)+" 已结案 · 获胜玩家 "+to_string(battle->winner)+
        "\n星球产权和私人仓库权限保持不变。",{},false,{}});
}
}
