#pragma once
#include "nautilus/nautilus_game.hpp"
#include <iomanip>
#include <sstream>

namespace nautilus::lan {
// 一条连接只能操作绑定的会话。只允许名单中的动作，不传位置、伤害或资产余额。
inline bool command(Game& game,uint64_t session,const std::string& line,int& result){
    std::istringstream in(line);
    std::string op;
    int64_t seq,id;
    if(!(in>>op>>seq)||seq<=0)return false;
    auto end=[&]{return (in>>std::ws).eof();};
    if(op=="I"){
        int w,s,f,a;
        if(!(in>>w>>s>>f>>a>>id)||!end()||w< -1||w>1||s< -1||s>1||
           f<0||f>63||id<0||a<0||!(a<=8||a==10||a==11||a==18||a==20))return false;
        auto rc=game.submit_player(session,seq,w,s,f,a,id);
        if(a||rc)result=rc;
        return true;
    }
    if(!(in>>id)||id<=0)return false;
    if(op=="F"){
        int action,count;
        int64_t item;
        if(!(in>>action>>item>>count)||!end()||item<0||action<1||action>6||count<1||count>999)return false;
        result=game.player_facility(session,seq,id,action,item,count);
        return true;
    }
    if(!end())return false;
    if(op=="S")result=game.switch_player_item(session,seq,id);
    else if(op=="C"&&id<=5)result=game.player_craft(session,seq,id);
    else if(op=="B"&&id<=5)result=game.player_build(session,seq,id,0);
    else if(op=="R")result=game.player_remove(session,seq,id);
    else return false;
    return true;
}
inline std::ostream& operator<<(std::ostream& o,Vec3 p){
    return o<<'['<<p.x<<','<<p.y<<','<<p.z<<']';
}
// 公共角色只发可见状态和装备模板。物品实例与钱包只从当前会话读取。
inline std::string snapshot(Game& g,uint64_t session,int seat,int result,uint64_t teammate,std::span<const nautilus_impact> impacts){
    const auto view=g.player_view(session).value();
    std::ostringstream o;
    o<<std::setprecision(11)<<"{\"self\":"<<view.self<<",\"seat\":"<<seat
     <<",\"tick\":"<<view.tick<<",\"result\":"<<result<<",\"gold\":"<<view.inventory.state.gold
     <<",\"day\":"<<g.home_state().day_fraction<<",\"weather\":"<<g.planet_state().weather;
    auto rows=[&](const char* name,const auto& data,auto write){
        o<<','<<std::quoted(name)<<":[";
        bool first=true;
        for(const auto& row:data){
            if(!first)o<<',';
            first=false;
            write(row);
        }
        o<<']';
    };
    o<<",\"teammate\":"<<teammate;
    rows("impacts",impacts,[&](auto& x){
        o<<'['<<x.event_id<<','<<x.tick<<','<<x.attacker_id<<','<<x.target_id<<','<<x.p<<','<<x.direction
         <<','<<x.contact_world<<','<<x.damage<<','<<x.flags<<','<<x.attacker_kind<<','<<x.target_kind<<','<<x.gear<<']';
    });
    rows("items",view.inventory.items,[&](auto& x){
        o<<'['<<x.id<<','<<std::quoted(x.definition_id)<<','<<std::quoted(x.name)<<','<<x.quantity<<','<<x.slot<<','<<x.target_slot<<']';
    });
    rows("actors",view.visible,[&](auto& x){
        o<<'['<<x.id<<','<<x.p<<','<<x.f<<','<<x.kind<<','<<x.mode<<','<<x.hp<<','<<x.max_health<<']';
    });
    std::vector<nautilus_actor_combat_frame> combat(g.combat_actor_count());
    g.read_combat_actors(combat);
    std::erase_if(combat,[&](auto& x){return std::none_of(view.visible.begin(),view.visible.end(),[&](auto& a){return a.id==x.id;});});
    rows("combat",combat,[&](auto& x){
        o<<"{\"id\":"<<x.id;
#define FIELD(k) o<<",\"" #k "\":"<<x.k
        FIELD(world_origin);FIELD(height_m);FIELD(stance);FIELD(dodge_phase);FIELD(moving);
        FIELD(flags);FIELD(stage);FIELD(gear);FIELD(elapsed_s);FIELD(duration_s);FIELD(windup_s);
        FIELD(active_s);FIELD(charge);FIELD(prepare);FIELD(jump);FIELD(evade_direction);
        FIELD(serial);FIELD(action_direction);FIELD(pose_phase);FIELD(guard_phase);FIELD(guard_gear);
        FIELD(primary_gear);FIELD(primary_binding);FIELD(secondary_gear);FIELD(secondary_binding);FIELD(switch_phase);
#undef FIELD
        o<<",\"animation\":"<<std::quoted(x.animation)<<",\"guard_animation\":"<<std::quoted(x.guard_animation)
         <<",\"aim_animation\":"<<std::quoted(x.aim_animation)<<",\"switch_animation\":"<<std::quoted(x.switch_animation);
        rows("gears",x.gears,[&](auto id){o<<id;});
        o<<'}';
    });
    rows("resources",g.resources(),[&](auto& x){o<<int(x.ready>0);});
    rows("bushes",g.bush_view(),[&](auto& x){o<<'['<<x.p<<','<<int(x.ready>0)<<']';});
    rows("buildings",g.buildings(),[&](auto& x){o<<'['<<x.id<<','<<x.kind<<','<<x.p<<','<<x.f<<']';});
    std::vector<nautilus_arrow> arrows(g.arrow_count());
    g.read_arrows(arrows);
    rows("arrows",arrows,[&](auto& x){o<<'['<<x.id<<','<<x.p<<','<<x.direction<<']';});
    o<<"}\n";
    return o.str();
}
}
