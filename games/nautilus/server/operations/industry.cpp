#include "catalog.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
using std::to_string;
using Building=WorldServices::Building;
using Job=WorldServices::Job;

std::string material(const SurfaceScene& scene,const gamekit::production::Ingredient& item){
    return scene.item_display_name(item.item)+" ×"+to_string(item.quantity);
}

void report(Operations& out,const WorldServices::OfflineReport& r,const SurfaceScene* scene){
    auto detail="离线工时 "+to_string(r.work_ms/1000)+" 秒 · 消耗电力 "+to_string(r.energy)+
        " · 运力 "+to_string(r.freight)+"\n交接时待领 "+to_string(r.pending_jobs.size())+" 单。";
    for(const auto& shift:r.shifts){
        detail+="\n设施 #"+to_string(shift.facility)+" · 第 "+to_string(shift.period)+" 班 · "+
            (shift.agent?"玩家 "+to_string(shift.agent)+" 代管":"重连补算")+" · 完工 "+to_string(shift.completed.size())+" 单";
        if(scene)for(const auto& job:shift.completed){
            detail+="\n工单 #"+to_string(job.job)+" · 排产已扣 "+material(*scene,job.input)+
                " · 产出 "+material(*scene,job.output);
        }
    }
    out.push_back({"经营","上次离线报告",detail,{},false,{}});
}

void housing(Operations& out,const Building& house,const std::string& name,const WorldServices::Workforce& town){
    uint64_t beds=0;
    std::string occupants;
    for(const auto& [resident,home]:town.homes)if(home==house.id){
        ++beds;
        occupants+="\n居民 #"+to_string(resident);
        const auto it=std::ranges::find(town.assignments,resident,&Job::resident);
        if(it!=town.assignments.end())occupants+=" · 第 "+to_string(town.period)+" 班 · 设施 #"+to_string(it->facility);
    }
    const auto detail="已入住 "+to_string(beds)+"/"+to_string(house.cells.size())+occupants;
    if(beds>=house.cells.size())out.push_back({"经营",name,detail,{},false,{}});
    else out.push_back({"经营","安置居民 · "+name,detail+"\n入住后可为同一区域的生产设施排班。",
        {470,house.id,house.revision,beds},false,[id=house.id](GameHost& host,const InstanceBinding& who,uint64_t tx){
            return host.services().move_in(who,tx,id);
        }});
}

bool production(Operations& out,const WorldServices& services,const SurfaceScene& scene,uint64_t character,
                const Building& site,uint64_t period,bool supplied){
    const auto id=site.id;
    const auto& def=*scene.building_definition(site.kind);
    const auto name=def.name+" #"+to_string(id);
    const auto& recipe=scene.movement_config().industry.construction.recipes.at(def.production->recipe);
    const auto line=services.jobs(id).value_or(WorldServices::Factory{});
    const auto now=services.event_tick()*simulation_step_ms;
    const bool running=supplied&&period>line.period;
    const auto elapsed=running&&now>line.now_ms?now-line.now_ms:0;
    const auto terms=material(scene,recipe.inputs.front())+" → "+material(scene,recipe.outputs.front())+
        " · 基础工时 "+to_string(recipe.duration_ms)+" 毫秒";
    if(running&&line.jobs.size()<def.production->capacity(site.level)&&
       (line.jobs.empty()||elapsed<line.jobs.back().remaining_ms(line.work_ms))){
        const auto last=line.jobs.empty()?0:line.jobs.back().job_id;
        const uint64_t key=std::hash<std::string>{}(terms);
        out.push_back({"经营","排产 · "+name,terms+"\n排产扣料，队列依次加工。整班结算后由本人领取。",
            {474,site.kind,id,period,last,site.revision,key>>32,key&UINT32_MAX},true,
            [id](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().start_job(who,id).has_value();}});
    }else if(line.jobs.empty())out.push_back({"经营",name,terms+"\n需先安排居民上岗，再供电并预留仓库运力。",{},false,{}});
    if(line.jobs.empty())return false;
    for(const auto& job:line.jobs){
        if(job.initiator!=character||job.ready_at_ms()>line.work_ms)continue;
        out.push_back({"经营","领取 · "+material(scene,job.plan.outputs.front()),name+" · 工单 #"+to_string(job.job_id)+
            "\n背包放不下时保留工单。",{476,site.kind,id,job.job_id,job.revision},false,
            [id,key=job.job_id,revision=job.revision](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().finish_job(who,id,key,revision);
            }});
    }
    const auto& last=line.jobs.back();
    const auto left=last.remaining_ms(line.work_ms);
    if(!left)return false;
    const auto label=name+" · "+to_string(line.jobs.size())+" 单";
    if(running&&elapsed>=left){
        out.push_back({"经营","结算工时 · "+label,"本班工时已满，核销电力和运力各 1 单位。成品需另行领取。",
            {475,site.kind,id,period,last.job_id,last.revision},false,
            [id,period](GameHost& host,const InstanceBinding&,uint64_t){return host.services().advance_job(id,period);}});
    }else{
        const auto status=running?"加工中，剩余 "+to_string((left-elapsed+999)/1000)+" 秒。":"暂停，请重新排班并供电。";
        out.push_back({"经营",label,status+"\n整班工时满后可结算。离线时由宿主在重连后补算。",{},false,{}});
    }
    return running;
}
}

void industry_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto instance=b.address.instance_id;
    const bool surface=world.directory().kind(instance)==SceneKind::surface;
    if(const auto previous=services.offline_report(b))report(out,*previous,surface?&world.surface_scene(instance):nullptr);
    if(!surface)return;
    const auto& scene=world.surface_scene(instance);
    const auto planet=scene.planet_id();
    if(world.directory().owner(planet)!=b.player_id)return;
    const auto sites=services.buildings(planet);
    if(sites.empty())return;
    const auto town=services.settlement(planet).value_or(WorldServices::Workforce{});
    const auto net=services.network(planet);
    uint64_t generator=0,store=0;
    int64_t output=0;
    std::vector<const Building*> factories,engines;
    for(const auto& site:sites){
        if(site.owner!=b.player_id)continue;
        const auto& def=*scene.building_definition(site.kind);
        if(def.housing)housing(out,site,def.name+" #"+to_string(site.id),town);
        if(def.warehouse&&!store)store=site.id;
        if(def.power_output>output){generator=site.id;output=def.power_output;}
        if(def.production)factories.push_back(&site);
        if(def.planetary_engine)engines.push_back(&site);
    }
    if(factories.empty()&&engines.empty())return;

    // 仓库向各设施配送，发动机直接接电。换线会清空当期配额，生产中保留原网。
    std::vector<WorldServices::Link> links;
    if(generator){
        if(store&&!factories.empty()){
            links.push_back({generator,store,true,false,0});
            for(auto site:factories)links.push_back({store,site->id,true,false,1});
        }
        for(auto engine:engines)links.push_back({generator,engine->id,true,false,0});
    }
    bool busy=false;
    for(auto site:factories){
        const auto supply=services.supply(site->id);
        const bool supplied=supply&&supply->period==town.period&&supply->available.energy&&supply->available.freight&&
            std::ranges::find(town.assignments,site->id,&Job::facility)!=town.assignments.end();
        if(supply&&supply->period==town.period){
            auto detail="电力 "+to_string(supply->available.energy)+" · 运力 "+to_string(supply->available.freight);
            if(!supply->path.empty())detail+=" · 发货地 #"+to_string(supply->path.front());
            out.push_back({"经营","设施 #"+to_string(site->id)+" · 第 "+to_string(town.period)+" 班配额",detail,{},false,{}});
        }
        if(production(out,services,scene,b.character_id,*site,town.period,supplied))busy=true;
    }
    if(busy)return;
    if(links.empty()){
        out.push_back({"经营","尚未联网","生产需要发电厂和仓库。行星发动机可直连发电厂。",{},false,{}});
        return;
    }
    const auto source="发电厂 #"+to_string(generator);
    if(links!=net.links){
        auto detail=source+" · 线路 "+to_string(links.size())+" 条";
        if(store&&!factories.empty())detail+="\n仓库 #"+to_string(store)+" 向每座生产设施提供电力线路和 1 单位运力。";
        if(!engines.empty())detail+="\n行星发动机直连发电厂。";
        if(net.revision)detail+="\n更新线路会清空本期配额。";
        out.push_back({"经营","接通电网与物流",detail,
            {471,planet,net.revision,net.period,generator,store,links.size(),sites.back().id},true,
            [revision=net.revision,links](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().connect(who,revision,links);
            }});
        return;
    }
    const auto next=std::max(town.period,net.period)+1;
    for(auto engine:engines){
        const auto title="行星发动机 #"+to_string(engine->id);
        const auto supply=services.supply(engine->id);
        if(supply&&supply->available.energy){
            out.push_back({"经营",title,"可用能量 "+to_string(supply->available.energy),{},false,{}});
            continue;
        }
        out.push_back({"经营","供能 · "+title,source+" 消耗木材 ×1，供应 "+to_string(output)+" 单位能量，取代原有配额。",
            {478,engine->id,generator,next,net.revision,uint64_t(output)>>32,uint64_t(output)&UINT32_MAX},true,
            [id=engine->id,generator,next,output](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().power_grid(who,next,generator,{{id,{output,0,0},1,0}});
            }});
    }
    if(factories.empty())return;
    if(!store||town.homes.empty()){
        out.push_back({"经营","准备生产","建造仓库，在同一地块建造住房并安置居民。",{},false,{}});
        return;
    }
    if(town.period>net.period&&!town.assignments.empty()){
        std::vector<WorldServices::Demand> needs;
        for(const auto& job:town.assignments)needs.push_back({job.facility,{1,0,1},1,store});
        out.push_back({"经营","发电配送 · 第 "+to_string(town.period)+" 班",
            source+" 消耗木材 ×1。每岗分配 1 单位电力与 1 单位仓库运力，取代原有配额。",
            {473,planet,town.period,net.revision,generator,store},true,
            [period=town.period,generator,needs](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().power_grid(who,period,generator,needs);
            }});
    }
    std::vector<Job> team;
    std::string roster;
    for(auto site:factories){
        const auto title=scene.building_definition(site->kind)->name+" #"+to_string(site->id);
        bool assigned=false;
        for(const auto& [resident,home]:town.homes){
            if(services.building(home)->region_id!=site->region_id)continue;
            if(!assigned&&team.size()<uint64_t(output)&&std::ranges::find(team,resident,&Job::resident)==team.end()){
                team.push_back({resident,site->id});
                roster+="\n居民 #"+to_string(resident)+" → "+title;
                assigned=true;
            }
            out.push_back({"经营","排班 · "+title+" · 居民 #"+to_string(resident),
                "第 "+to_string(next)+" 班，消耗浆果 ×1。替换本星上期岗位，随后请发电配送。",
                {472,site->kind,site->id,resident,next,net.revision,net.period},true,
                [next,resident,id=site->id](GameHost& host,const InstanceBinding& who,uint64_t){
                    return host.services().start_shift(who,next,{{resident,id}});
                }});
        }
    }
    if(team.size()>1){
        const uint64_t key=std::hash<std::string>{}(roster);
        out.push_back({"经营","联合排班 · 第 "+to_string(next)+" 班",
            "消耗浆果 ×"+to_string(team.size())+"，替换本星上期岗位。随后请发电配送。"+roster,
            {477,planet,next,net.revision,net.period,key>>32,key&UINT32_MAX},true,
            [next,team](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().start_shift(who,next,team);
            }});
    }
}
}
