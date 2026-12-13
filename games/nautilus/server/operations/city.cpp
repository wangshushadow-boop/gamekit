#include "catalog.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus::lan {
namespace {
using Kind=business::civilization::city_services::Kind;
using ServiceView=business::civilization::city_services::ServiceView;
using std::to_string;

std::string venue_name(Kind kind){
    switch(kind){
        case Kind::port:return "港口船坞";
        case Kind::market:return "星际市场";
        case Kind::quests:return "任务大厅";
        case Kind::property:return "星图产权中心";
        case Kind::bank:return "金融仓储中心";
        case Kind::guild:return "公会大厅";
        case Kind::clinic:return "医疗与住宿";
        case Kind::research:return "科研工坊";
        case Kind::casino:return "赌场 · 六面骰";
        case Kind::exhibition:return "星际博览会";
    }
    return {};
}

void visit(Operations& out,const ServiceView& view){
    const auto& v=view.venue;
    const bool dice=v.kind==Kind::casino;
    const auto price=v.fee?to_string(v.fee)+" 金币":"免费";
    const auto title=venue_name(v.kind)+" · "+(v.open?price:"已闭馆");
    std::string detail(view.rules);
    if(dice)detail+="\n已收集 "+to_string(view.distinct_faces)+"/6 种点数。";
    if(view.session){
        const auto& last=*view.session;
        detail+="\n上次结算 #"+to_string(last.session)+" · 已收 "+to_string(last.fee)+" 金币";
        if(dice)detail+=" · 掷出 "+to_string(*view.result)+" 点";
    }
    if(!v.open){
        out.push_back({"黑洞主城",title,detail,{},false,{}});
        return;
    }
    detail+=dice?"\n确认后开始新一局。":"\n选择此项登记到访。";
    out.push_back({"黑洞主城",title,detail,
        {270,v.id,v.fee&UINT32_MAX,v.fee>>32,v.rules_revision>>32,v.rules_revision&UINT32_MAX},v.fee!=0,
        [v](GameHost& host,const InstanceBinding& who,uint64_t tx){
            return host.services().visit(who,{v.id,tx,v.fee,v.rules_revision}).has_value();
        }});
}

void progress(Operations& out,const WorldServices::Quest& quest){
    const auto round=quest.round;
    const auto title=std::string(quest.sample?"探索取样":"日常勘探")+" #"+to_string(round);
    auto detail="首次发现 "+to_string(quest.progress)+"/"+to_string(quest.target)+
        " · 奖励种子 ×"+to_string(quest.quantity);
    if(quest.sample)detail+="\n木材样本 ×"+to_string(quest.sample->quantity)+(quest.delivered?"（已交付）":"");
    if(quest.completed){
        out.push_back({"委托","领取奖励 · "+title,detail,{274,round},false,
            [round](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().claim_survey(who,round);}});
    }else if(quest.sample&&quest.progress==quest.target){
        out.push_back({"委托","交付木材 · "+title,detail+"\n确认后从背包扣除样本。",{273,round},true,
            [round](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().deliver_sample(who,round);}});
    }else{
        out.push_back({"委托",title,detail+"\n去地表采木或采石。每颗星球上的同一种资源只计首次发现。",{},false,{}});
    }
}
}

void city_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto journal=services.journal(b);
    if(!journal)return;
    const auto& directory=world.directory();
    const auto instance=b.address.instance_id;
    const bool interior=directory.kind(instance)==SceneKind::interior;
    const auto planet=directory.mounts().at(instance).planet_id;
    bool sampling=interior&&planet&&directory.selectable(b.address);
    const auto next=journal->latest+1;
    const bool available=next&&(journal->pending.empty()||journal->pending.back().completed);
    if(interior&&!planet){
        for(const auto& view:services.venues(b)){
            visit(out,view);
            const auto& v=view.venue;
            if(!available||v.kind!=Kind::quests||!v.open||v.fee)continue;
            sampling=true;
            const auto day=services.survey_day();
            if(journal->last_day>=day)continue;
            out.push_back({"委托","接取日常勘探","每个世界日限接一次。首次发现一种资源，奖励种子 ×1。",
                {271,v.id,v.rules_revision>>32,v.rules_revision&UINT32_MAX,day,next},false,
                [desk=v.id](GameHost& host,const InstanceBinding& who,uint64_t){
                    return host.services().accept_daily(who,desk).has_value();
                }});
        }
    }
    for(const auto& quest:journal->pending)progress(out,quest);
    if(available&&sampling){
        out.push_back({"委托","接取探索取样","首次发现一种资源，再交付木材 ×1。奖励种子 ×2。",
            {272,next,instance},false,[next](GameHost& host,const InstanceBinding& who,uint64_t){
                const auto [reward,sample]=host.services().sample_terms();
                return host.services().accept_survey(who,next,1,reward,sample);
            }});
    }
}
}
