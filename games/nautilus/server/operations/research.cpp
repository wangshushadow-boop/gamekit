#include "catalog.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
using std::to_string;
using View=WorldServices::TechnologyView;
constexpr uint64_t materials=1,required=2;

std::string summary(const WorldServices& services,uint64_t id,const View& view,uint64_t me){
    auto text="发起人 #"+to_string(view.owner)+" · 进度 "+to_string(view.progress.points)+"/"+to_string(view.progress.required);
    if(view.progress.unlocked())
        text+=services.unlocked(id,materials,me)?" · 已解锁 · 有使用权":" · 已解锁 · 无使用权";
    else text+="\n在地表亲自采集木材、石料或浆果，每投入一件增加 1 点。";
    if(view.samples){
        text+="\n样本";
        if(view.samples&NAUTILUS_FOUND_WOOD)text+=" · 木材";
        if(view.samples&NAUTILUS_FOUND_STONE)text+=" · 石料";
        if(view.samples&NAUTILUS_FOUND_BERRY)text+=" · 浆果";
    }
    for(auto [character,points]:view.contributions)
        text+="\n角色 #"+to_string(character)+(character==me?"（我）":"")+" 贡献 "+to_string(points)+" 点";
    return text;
}

void contribute(Operations& out,const GameHost& world,const InstanceBinding& b,uint64_t project,const View& view){
    const auto& scene=world.surface_scene(b.address.instance_id);
    const auto& roles=scene.movement_config().items.inventory.roles;
    const auto inventory=world.capture_character(b.character_id);
    auto sample=[&](uint32_t kind,const std::string& item){
        const auto fact=world.services().survey(b,kind);
        if(!fact||std::ranges::none_of(inventory.stacks,[&](const auto& stack){return stack.definition_id==item;}))return;
        const auto name=scene.item_display_name(item);
        out.push_back({"科研工坊","投入"+name+" · 项目 #"+to_string(project),
            "使用本星勘探记录 #"+to_string(fact->fact_id)+"，从你的背包扣除"+name+" ×1。成果归发起人，贡献不含使用权。",
            {633,project,materials,fact->fact_id,view.progress.points},true,
            [project,proof=fact->fact_id](GameHost& host,const InstanceBinding& who,uint64_t tx){
                return host.services().research(who,project,tx,materials,proof,1);
            }});
    };
    sample(NAUTILUS_FOUND_WOOD,roles.wood);
    sample(NAUTILUS_FOUND_STONE,roles.stone);
    sample(NAUTILUS_FOUND_BERRY,roles.berry);
}

void manage(Operations& out,const GameHost& world,const InstanceBinding& b,const WorldServices::Venue& workshop,
            uint64_t project,const View& view){
    const auto revision=workshop.rules_revision;
    // 新授权要求同场。撤销不依赖对方在线，撤回投入资格也不会清除贡献或许可。
    auto permission=[&](uint64_t member,bool license,bool enable){
        const uint64_t code=license?(enable?634:635):(enable?631:632);
        const std::string action=license?(enable?"授予技术许可":"收回技术许可"):(enable?"允许投入":"停止协作");
        const auto detail=license?"技术许可只影响成果使用权，不允许转授。":"协作只允许本人投入样本，停止后保留已记贡献。";
        out.push_back({"科研工坊",action+" · 角色 #"+to_string(member),"项目 #"+to_string(project)+"\n"+detail,
            {code,project,member,workshop.id,revision>>32,revision&UINT32_MAX,view.progress.points},true,
            [project,member,license,enable](GameHost& host,const InstanceBinding& who,uint64_t){
                return license?host.services().license(who,project,materials,member,enable)
                              :host.services().authorize_research(who,project,member,enable);
            }});
    };
    for(auto member:view.collaborators)permission(member,false,false);
    for(auto member:view.licenses)permission(member,true,false);
    for(const auto& person:world.services().contacts(b)){
        if(!person.together||!person.can_invite)continue;
        const auto member=world.online_players().at(person.player).character_id;
        if(view.progress.can_research&&!view.collaborators.contains(member))permission(member,false,true);
        if(view.progress.unlocked()&&!view.licenses.contains(member))permission(member,true,true);
    }
}
}

void research_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto projects=services.research_projects(b.character_id,materials);
    const bool surface=world.directory().kind(b.address.instance_id)==SceneKind::surface;
    for(const auto& [id,view]:projects){
        out.push_back({"科研工坊","材料研究 #"+to_string(id),summary(services,id,view,b.character_id),{},false,{}});
        if(surface&&view.progress.can_research&&(view.owner==b.character_id||view.collaborators.contains(b.character_id)))
            contribute(out,world,b,id,view);
    }
    for(const auto& service:services.venues(b)){
        const auto& v=service.venue;
        if(v.kind!=business::civilization::city_services::Kind::research||!v.open||v.fee)continue;
        for(const auto& [id,view]:projects){
            if(view.owner!=b.character_id)continue;
            manage(out,world,b,v,id,view);
            return;
        }
        out.push_back({"科研工坊","发起材料研究","投入 "+to_string(required)+" 件样本解锁技术。可在工坊邀请同场角色协作，解锁后单独授予使用权。",
            {630,v.id,v.rules_revision>>32,v.rules_revision&UINT32_MAX,materials,required},false,
            [](GameHost& host,const InstanceBinding& who,uint64_t tx){
                return host.services().start_research(who,tx,{{materials,required}});
            }});
        return;
    }
}
}
