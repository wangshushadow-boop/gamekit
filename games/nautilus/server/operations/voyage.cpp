#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
std::string port(const WorldDirectory& directory,InstanceAddress at){
    const auto planet=directory.mounts().at(at.instance_id).planet_id;
    const auto kind=directory.kind(at.instance_id);
    if(kind==SceneKind::space)return "太空";
    if(!planet)return "黑洞主城";
    return std::string(kind==SceneKind::interior?"空间站":"公共星地表")+" · 星球 "+std::to_string(planet);
}

void discoveries(Operations& out,const GameHost& world,const InstanceBinding& b){
    if(world.directory().kind(b.address.instance_id)!=SceneKind::surface)return;
    std::string detail;
    const auto found=[&](uint32_t discovery,const char* name){
        if(world.services().survey(b,discovery))detail+=std::string(name)+"  ";
    };
    found(NAUTILUS_FOUND_BERRY,"浆果");
    found(NAUTILUS_FOUND_WOOD,"木材");
    found(NAUTILUS_FOUND_STONE,"石料");
    if(detail.empty())detail="暂无记录";
    out.push_back({"航行","本星勘探记录","亲自发现的资源 · "+detail+
        "\n在地表菜单采石、采木。同一星球的同种资源只记录一次。",{},false,{}});
}
}

void voyage_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    discoveries(out,world,b);
    if(world.services().active_contest(b.player_id))return;
    const auto& directory=world.directory();
    const auto ship=world.services().ship(WorldServices::shuttle_id);
    if(!ship||ship->address.universe_id!=b.address.universe_id||!directory.selectable(ship->address))return;
    const auto crew=ship->crew();
    const auto status=port(directory,ship->address)+" · 实例 "+std::to_string(ship->address.instance_id)+
        " · 在船 "+std::to_string(crew.size())+" 人";
    if(ship->address!=b.address){
        out.push_back({"航行","公共客船停靠位置",status+"\n从星图前往停靠实例后可登船。",{},false,{}});
        return;
    }
    if(std::ranges::find(crew,b.character_id)==crew.end()){
        const uint64_t seat=ship->driver()?1:0;
        if(seat>=ship->seats.size()||ship->seats[seat]){
            out.push_back({"航行","公共客船已满",status,{},false,{}});
            return;
        }
        out.push_back({"航行",seat?"登船 · 乘员位":"登船 · 驾驶位",
            status+(seat?"\n随驾驶员一起航行，无需支付航费。":"\n可以独自出航或等候一名乘员，航费由你支付。"),
            {200+seat,ship->revision>>32,ship->revision&UINT32_MAX},true,
            [seat](GameHost& host,const InstanceBinding& who,uint64_t){
                // 公共客船通过同一停靠实例的港口菜单登船，没有独立的舱门坐标。
                return host.services().board(who,WorldServices::shuttle_id,seat,0,0);
            }});
        return;
    }
    const bool pilot=ship->driver()==b.character_id;
    out.push_back({"航行","下船",status+(pilot?" · 驾驶位":" · 乘员位")+"\n下船后可自行旅行。",{202},false,
        [](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().disembark(who,WorldServices::shuttle_id);
        }});
    if(!pilot)return;
    for(const auto& leg:world.services().shuttle_routes(b)){
        // 确认时同时核对船员、目录与航图版本。费用和泊位只使用服务端复算的方案。
        out.push_back({"航行","启航至 "+port(directory,leg.destination),status+
            "\n驾驶员支付 "+std::to_string(leg.cost)+" 金币。全体乘员在线才能启航。",
            {203,leg.destination.instance_id,ship->revision>>32,ship->revision&UINT32_MAX,
             leg.chart_revision>>32,leg.chart_revision&UINT32_MAX,leg.route_revision>>32,leg.route_revision&UINT32_MAX},
            true,[leg](GameHost& host,const InstanceBinding& who,uint64_t tx){
                return host.services().sail(who,leg,0,tx);
            }});
    }
}
}
