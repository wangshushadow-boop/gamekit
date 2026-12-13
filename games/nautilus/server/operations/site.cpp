#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <cmath>

namespace nautilus::lan {
namespace {
using std::to_string;
namespace land=business::industry::terraforming;
constexpr uint32_t region=NAUTILUS_TERRAIN_WIDTH+1; // 北极以南第一块 8×7 地表
constexpr uint32_t south=(land::rows-1)*land::columns;

// 客户端只能回传服务端列出的方案。地形版本和报价摘要分成 32 位，避免跨端整数舍入。
std::vector<uint64_t> selection(uint32_t action,uint32_t kind,uint32_t cell,uint64_t revision,
        const land::AccessDecision& permit,const std::string& quote){
    const uint64_t key=std::hash<std::string>{}(to_string(permit.request.planet)+"/"+
        to_string(permit.revision)+"/"+quote);
    return {action,kind,cell,revision>>32,revision&UINT32_MAX,key>>32,key&UINT32_MAX};
}

void earthworks(Operations& out,const WorldServices& services,const InstanceBinding& b,
                const SurfaceScene& scene,uint32_t code,bool dig,bool raise){
    WorldServices::Edits edits;
    if(dig)edits.terrain.push_back({{1,3,2,1},-300});
    if(raise)edits.terrain.push_back({{0,5,1,1},900});
    const auto plan=services.preview(b,region,edits);
    if(!plan)return;
    const auto& after=plan->after;
    if(dig&&(after.heights_cm[25]<=-scene.radius()*100||after.heights_cm[26]<=-scene.radius()*100))return;
    const auto& stone=scene.movement_config().items.inventory.roles.stone;
    std::string title=dig?(raise?"挖库与堆山":"开挖水库"):"堆山";
    auto detail="地块 "+to_string(region)+" · "+scene.item_display_name(stone)+" ×"+to_string(plan->materials);
    if(dig){
        const auto water=after.volumes_m3[25]+after.volumes_m3[26];
        detail+="\n25、26 格各下挖 3 米，预计库区蓄水 "+to_string(std::lround(water*1000))+" 升。";
        if(water>plan->before.volumes_m3[25]+plan->before.volumes_m3[26])title+=" · 引水入库";
    }
    if(raise)detail+="\n40 格堆高 9 米。";
    detail+="\n共影响 "+to_string(plan->impacts.size())+" 格。";
    if(plan->downstream_risk)detail+="下游水量将改变，确认即接受淹水风险。";
    out.push_back({"地形",title,detail,
        selection(code,region,dig?26:40,plan->before.revision,plan->permit,detail+stone),true,
        [draft=*plan](GameHost& host,const InstanceBinding& who,uint64_t)mutable{
            draft.edits.accept_downstream=true;
            return host.services().terraform(who,draft);
        }});
    PlotPreview preview{region,{},{}};
    if(dig)preview.cells={25,26};
    if(raise)preview.cells.push_back(40);
    out.back().plot=std::move(preview);
}

void offer(Operations& out,const SurfaceScene& scene,const BuildingDefinition& def,
           const WorldServices::BuildPlan& plan){
    const auto& site=plan.building;
    const auto cell=site.cells.front();
    auto title=def.name+" · "+to_string(cell)+" 格";
    auto detail="地块 "+to_string(site.region_id)+" · 地基 "+to_string(site.base_cm)+
        " 厘米 · 入口 "+to_string(site.entrance)+" 格\n消耗";
    std::string items;
    for(const auto& cost:plan.cost){
        detail+="  "+scene.item_display_name(cost.item)+" ×"+to_string(cost.quantity);
        items+="/"+cost.item;
    }
    out.push_back({"建造",title,detail,
        selection(430,def.id,cell,plan.terrain_revision,plan.permit,detail+items),true,
        [plan](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().build(who,plan);
        }});
    out.back().plot=PlotPreview{site.region_id,site.cells,site.entrance};
}
}

void site_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    if(world.directory().kind(b.address.instance_id)!=SceneKind::surface)return;
    const auto& scene=world.surface_scene(b.address.instance_id);
    const auto& services=world.services();
    const auto planet=scene.planet_id();
    if(services.access(b.player_id,planet,WorldServices::Action::terraform).allowed){
        earthworks(out,services,b,scene,431,true,true);
        earthworks(out,services,b,scene,432,true,false);
        earthworks(out,services,b,scene,433,false,true);
    }
    if(!services.access(b.player_id,planet,WorldServices::Action::build).allowed)return;
    // 相邻两格分别留给建筑和入口。北侧依次向南扩建，南侧可单独布局动力和生产设施。
    const auto& definitions=scene.building_definitions();
    if(definitions.empty())return;
    auto next=[&](uint32_t first,uint32_t end){
        for(uint32_t cell=first;cell<end;cell+=2){
            if(!services.plan_build(b,region,definitions.front().id,{cell},cell+1))continue;
            for(const auto& def:definitions)
                if(auto plan=services.plan_build(b,region,def.id,{cell},cell+1))offer(out,scene,def,*plan);
            return;
        }
    };
    next(0,south);
    next(south,south+2);
    next(south+2,south+land::columns);
}
}
