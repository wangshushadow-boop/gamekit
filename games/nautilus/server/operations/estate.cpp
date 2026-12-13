#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <set>

namespace nautilus::lan {
namespace {
using Action=WorldServices::Action;
using std::to_string;

struct Permission {uint64_t code;Action action;const char* name;};
constexpr Permission permissions[]={
    {402,Action::land,"登陆"},{404,Action::build,"建设"},
    {406,Action::terraform,"地形改造"},{408,Action::defend,"防守"}
};

void visitors(Operations& out,const WorldServices& services,const InstanceBinding& b,
              uint64_t planet,const std::set<uint64_t>& contacts){
    // 即使离线、解除好友或屏蔽，星主仍能收回原先授予的每项权限。
    auto guests=contacts;
    for(auto id:services.delegates(b,planet))guests.insert(id);
    for(auto guest:guests){
        for(const auto& [code,action,name]:permissions){
            const auto access=services.access(guest,planet,action);
            const bool grant=!access.allowed;
            if(grant&&!contacts.contains(guest))continue;
            const auto title=std::string(grant?"授予":"收回")+name+" · 玩家 "+to_string(guest)+" · 星球 "+to_string(planet);
            auto detail="仅变更星球 "+to_string(planet)+" 的"+name+"权限，其他权限保持不变。";
            if(!grant&&action==Action::land)detail+="已在场的访客不会被强制移出。";
            out.push_back({"访客授权",title,detail,
                {code+access.allowed,planet,guest,access.revision>>32,access.revision&UINT32_MAX,
                 access.directory_revision>>32,access.directory_revision&UINT32_MAX},true,
                [planet,guest,action,grant](GameHost& host,const InstanceBinding& who,uint64_t){
                    return host.services().delegate(who,planet,guest,action,grant);
                }});
        }
    }
}

void purchase(Operations& out,const WorldServices::Quote& quote,const std::string& detail,bool home){
    const auto price=to_string(quote.amount)+" 金币";
    out.push_back({"星球产权","购买星球 "+to_string(quote.subject)+" · "+price,
        detail+"\n确认后扣除 "+price+(home?"，保留原家园。":"，设为首颗家园。"),
        {400,quote.subject,quote.amount&UINT32_MAX,quote.amount>>32,quote.revision>>32,quote.revision&UINT32_MAX},true,
        [quote](GameHost& host,const InstanceBinding& who,uint64_t tx){
            return host.services().buy_planet(who,tx,quote);
        }});
}
}

void estate_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& directory=world.directory();
    const auto& services=world.services();
    const auto home=directory.home(b.player_id);
    const auto current=directory.mounts().at(b.address.instance_id).planet_id;
    const bool city=!current&&directory.kind(b.address.instance_id)==SceneKind::interior;
    const auto count=directory.owned_count(b.player_id);
    out.push_back({"星球产权","持有星球 "+to_string(count)+" 颗",
        "在主城查看部分无主星报价，或通过星图登陆其他无主星就地询价。公共星不可购买。",{},false,{}});
    std::set<uint64_t> contacts;
    if(count&&(city||directory.owner(current)==b.player_id)){
        const auto people=services.contacts(b);
        for(bool together:{true,false})for(const auto& person:people){
            if(contacts.size()==4)break;
            if(person.can_invite&&person.together==together&&(together||person.friends))contacts.insert(person.player);
        }
        out.push_back({"访客授权","管理访客",
            "在主城管理所有持有星球，或登陆自己的星球管理本星。优先列出同场玩家，其次列出好友，最多四人。已授予的权限可随时收回。",{},false,{}});
    }
    // 主城只列一小批可购目标。其他星球可到地表询价，避免每次菜单刷新发送整张星图。
    unsigned offered=0;
    for(const auto& [planet,at]:directory.placements()){
        if(at.universe_id!=b.address.universe_id)continue;
        const auto owner=directory.owner(planet);
        const bool mine=owner==b.player_id;
        const auto& record=directory.planets().at(planet);
        const bool sale=!owner&&!record.public_access;
        if(sale&&planet!=current){
            if(!city||offered>=4||!directory.has_surface(at.universe_id,planet))continue;
            ++offered;
        }
        const auto land=services.access(b.player_id,planet,Action::land);
        if(!land.allowed&&planet!=current)continue;
        std::string status=record.public_access?"公共星":sale?"无主星":mine?(home==planet?"我的家园":"我的星球"):"私人星球";
        auto detail=status+" · 类型 "+to_string(record.planet_type_id)+" · 坐标 "+
            to_string(at.x)+"，"+to_string(at.y)+"，"+to_string(at.z);
        if(sale){
            const auto quote=services.planet_quote(b,planet);
            if(quote)purchase(out,*quote,detail,home!=0);
            else if(planet!=current)continue;
            else detail+="\n当前无法购买，请核对持有上限和认领规则。";
        }
        if(owner&&!mine){
            std::string rights;
            for(const auto& right:permissions)
                if(services.access(b.player_id,planet,right.action).allowed)rights+=" · "+std::string(right.name);
            detail+=rights.empty()?"\n暂无权限":"\n已获权限"+rights;
            if(!land.allowed)detail+="\n离开后需获得登陆授权才能返回。";
        }
        const auto dest=world.destination(at.universe_id,planet,0,b.player_id);
        const auto label=status+" "+to_string(planet);
        if(dest&&*dest!=b.address&&land.allowed){
            out.push_back({"星球产权","登陆 · "+label,detail,
                {401,planet,dest->instance_id,land.revision>>32,land.revision&UINT32_MAX,
                 land.directory_revision>>32,land.directory_revision&UINT32_MAX},false,
                [target=*dest](GameHost& host,const InstanceBinding& who,uint64_t){
                    return host.move_player(who,target).has_value();
                }});
        }else out.push_back({"星球产权",label,detail+(planet==current?"\n当前位置":"\n暂无可用分线"),{},false,{}});
        if(mine&&(city||planet==current))visitors(out,services,b,planet,contacts);
    }
}
}
