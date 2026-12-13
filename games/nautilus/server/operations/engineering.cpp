#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
using std::to_string;
using Project=WorldServices::EngineeringProject;
using Kind=WorldServices::Relocation::Kind;

std::string position(PlanetPlacement p){
    return "("+to_string(p.x)+"，"+to_string(p.y)+"，"+to_string(p.z)+")";
}

std::string summary(const Project& p){
    const auto& r=p.request;
    auto detail="星球 "+to_string(r.planet)+" · 发动机 #"+to_string(r.engine)+" · 能耗 "+
        to_string(p.spent)+"/"+to_string(p.energy)+"\n"+position(p.origin)+" → "+position(r.destination);
    if(!r.target)return detail+"\n沿途无天体阻挡，抵达时更新星图，原星球与设施保留。";
    auto count=[&](Kind kind){
        return to_string(std::ranges::count(p.relocations,kind,&WorldServices::Relocation::kind));
    };
    return detail+"\n仅与目标星 "+to_string(r.target)+" 相遇。合并后永久移除目标星及其地表，保留星球 "+
        to_string(r.planet)+"。\n安置清单 · 地表 "+count(Kind::instance)+" · 家园 "+count(Kind::home)+
        " · 角色 "+count(Kind::character)+" · 随身物品 "+count(Kind::inventory)+" · 改接航段 "+count(Kind::route)+
        "\n任一自有星受保护或清单变化时拒绝推进。";
}

// 操作参数有限，绑定完整清单及其版本，不向客户端发布访客或物品编号。
uint64_t signature(const Project& p,const std::string& detail){
    auto terms=to_string(p.id)+"|"+to_string(p.directory_revision)+"|"+to_string(p.period)+"|"+detail;
    for(const auto& a:p.relocations)
        terms+="|"+to_string(uint32_t(a.kind))+","+to_string(a.id)+","+to_string(a.revision);
    return std::hash<std::string>{}(terms);
}

void offer(Operations& out,const WorldServices& services,const InstanceBinding& b,
           const WorldServices::EngineeringRequest& r,uint64_t direction){
    const auto title=r.target?"撞击合并 · 星球 "+to_string(r.target):"迁移至 "+position(r.destination);
    const auto project=services.preview_engineering(b,r);
    if(!project){
        const auto hits=services.encounters(r);
        std::string reason="请检查星间距离、占用中的工程和交战状态。";
        if(!hits.empty()&&!hits.front().planet)reason="轨迹经过黑洞，禁止点火。";
        else if(!hits.empty()&&hits.front().planet!=r.target)reason="轨迹被其他星球阻挡。";
        else if(r.target)reason="请检查安全声明、目标星资产和委托、访客登陆权及安置容量。";
        out.push_back({"行星工程",title+" · 不可用",reason,{},false,{}});
        return;
    }
    const auto& p=*project;
    const auto detail=summary(p);
    const auto key=signature(p,detail);
    const auto energy=uint64_t(p.energy);
    out.push_back({"行星工程",title,detail+"\n确认点火后，在经营页供能，再按期推进。",
        {r.target?701u:700u,r.target?r.target:direction,r.engine>>32,r.engine&UINT32_MAX,
         energy&UINT32_MAX,energy>>32,key>>32,key&UINT32_MAX},true,
        [p](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().start_engineering(who,p).has_value();
        }});
}

void controls(Operations& out,const GameHost& world,const Project& p){
    const auto& services=world.services();
    const auto& directory=world.directory();
    const auto& r=p.request;
    const auto title="工程 #"+to_string(p.id);
    const auto detail=summary(p);
    const auto id=p.id;
    out.push_back({"行星工程",(p.paused?"恢复 · ":"暂停 · ")+title,detail,
        {p.paused?703u:702u,id>>32,id&UINT32_MAX,p.period>>32,p.period&UINT32_MAX},false,
        [id,pause=!p.paused](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().pause_engineering(who,id,pause);
        }});
    out.push_back({"行星工程","取消 · "+title,detail+"\n已消耗能量不会退还，星球留在起点。",
        {704,id>>32,id&UINT32_MAX,p.period>>32,p.period&UINT32_MAX,p.paused},true,
        [id](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().cancel_engineering(who,id);
        }});
    if(p.paused)return;
    const auto power=services.supply(r.engine);
    std::string blocked;
    if(directory.revision()!=p.directory_revision)blocked="星图版本已变化，请取消并重新预览。";
    else if(!power||power->period<=p.period||!power->available.energy)blocked="请在经营页为发动机供能。";
    if(r.target)for(const auto& [planet,owner]:directory.owners()){
        if(owner!=r.owner)continue;
        const auto protection=services.declaration(planet);
        if(protection&&protection->active(services.event_tick())){
            blocked="星球 "+to_string(planet)+" 受安全声明保护，禁止主动撞击。";
            break;
        }
    }
    if(!blocked.empty()){
        out.push_back({"行星工程",title+" · 暂不能推进",blocked,{},false,{}});
        return;
    }
    const auto cost=std::min(power->available.energy,p.energy-p.spent);
    const auto key=signature(p,detail+"|"+to_string(power->network_revision)+"|"+to_string(power->period));
    out.push_back({"行星工程","推进 · "+title,detail+"\n本次消耗 "+to_string(cost)+" 单位能量。"+
        (cost==p.energy-p.spent?"确认后抵达并立即更新星图。":"后续需再次供能。"),
        {707,id>>32,id&UINT32_MAX,uint64_t(cost)>>32,uint64_t(cost)&UINT32_MAX,key>>32,key&UINT32_MAX},true,
        [id](GameHost& host,const InstanceBinding&,uint64_t){
            return host.services().advance_engineering(id);
        }});
}
}

void engineering_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& directory=world.directory();
    const auto instance=b.address.instance_id;
    if(directory.kind(instance)!=SceneKind::surface)return;
    const auto& scene=world.surface_scene(instance);
    const auto planet=scene.planet_id();
    if(directory.owner(planet)!=b.player_id)return;
    const auto& services=world.services();
    if(const auto p=services.active_engineering(planet)){
        if(p->request.owner==b.player_id)controls(out,world,*p);
        return;
    }
    for(const auto& site:services.buildings(planet)){
        if(site.owner!=b.player_id||!scene.building_definition(site.kind)->planetary_engine)continue;
        const auto origin=directory.placements().at(planet);
        // 每轴正负方向各提供一份能源的航程。坐标在星图边界时跳过越界方向。
        uint64_t direction=0;
        for(auto axis:{&PlanetPlacement::x,&PlanetPlacement::y,&PlanetPlacement::z}){
            for(int step:{1000,-1000}){
                ++direction;
                auto dest=origin;
                auto& value=dest.*axis;
                if((step>0&&value>INT64_MAX-step)||(step<0&&value<INT64_MIN-step))continue;
                value+=step;
                offer(out,services,b,{b.player_id,planet,site.id,0,dest},direction);
            }
        }
        for(const auto& [target,at]:directory.placements()){
            if(target==planet||at.universe_id!=origin.universe_id||directory.owner(target)!=b.player_id)continue;
            offer(out,services,b,{b.player_id,planet,site.id,target,at},0);
        }
    }
}
}
