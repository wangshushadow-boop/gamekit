#include "catalog.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus::lan {
namespace {
// 成员版本是完整的 64 位计数，拆成两段后经客户端转发仍可精确比对。
std::vector<uint64_t> selection(uint64_t code,uint64_t target,uint64_t revision){
    return {code,target,revision>>32,revision&UINT32_MAX};
}

std::string place(const WorldDirectory& directory,uint64_t instance){
    const auto planet=directory.mounts().at(instance).planet_id;
    std::string name;
    switch(directory.kind(instance)){
        case SceneKind::surface:name="星球 "+std::to_string(planet);break;
        case SceneKind::space:name="太空";break;
        case SceneKind::interior:name=planet?"室内":"黑洞主城";break;
        case SceneKind::dungeon:name="副本";break;
    }
    return name+" · 实例 "+std::to_string(instance);
}

void team(Operations& out,const GameHost& world,const InstanceBinding& b,const WorldServices::Membership& me){
    const auto& services=world.services();
    const auto& online=world.online_players();
    if(!me.party){
        const auto invitation=services.party_invitation(me.player);
        if(!invitation){
            out.push_back({"队伍","创建队伍","成为队长，邀请同一实例的玩家同行。",{100},false,
                [](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().create_party(who);}});
            return;
        }
        const auto captain="玩家 "+std::to_string(invitation);
        const auto it=online.find(invitation);
        if(it!=online.end()&&it->second.address==b.address){
            out.push_back({"队伍","加入 "+captain+" 的队伍","加入后队长可带同场全队旅行。你可以随时申请离队。",
                selection(102,invitation,me.revision),true,[invitation](GameHost& host,const InstanceBinding& who,uint64_t){
                    return host.services().join_party(who,invitation);
                }});
        }else out.push_back({"队伍",captain+" 邀请你入队","与队长在同一实例会合后可以加入。",{},false,{}});
        out.push_back({"队伍","拒绝 "+captain+" 的邀请","取消这次入队邀请。",{103,invitation},false,
            [invitation](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().decline_party(who,invitation);}});
        return;
    }

    const bool leader=me.party==me.player;
    const auto members=services.party_members(me.party);
    bool together=true;
    std::string roster;
    for(auto id:members){
        const auto it=online.find(id);
        if(it==online.end()||it->second.address!=b.address)together=false;
        roster+=id==me.party?"队长 ":"队员 ";
        roster+=std::to_string(id)+(id==me.player?"（我）":"")+" · ";
        if(it==online.end())roster+="离线\n";
        else if(it->second.address!=b.address&&!world.directory().selectable(it->second.address))roster+="非公开实例\n";
        else roster+=place(world.directory(),it->second.address.instance_id)+"\n";
    }
    if(!together)roster+="全员在同一实例会合后，队长可以带队旅行。";
    out.push_back({"队伍","我的队伍 · "+std::to_string(members.size())+" 人",roster,{},false,{}});
    out.push_back({"队伍",leader?"解散队伍":"离开队伍",leader?"全体成员将离队，未接受的邀请会撤销。":"退出临时队伍，保留公会身份。",
        selection(104,me.party,me.revision),true,[](GameHost& host,const InstanceBinding& who,uint64_t){
            return host.services().leave_party(who);
        }});
    if(!leader||!together||members.size()<2)return;
    // 只显示星图中可直接选择的公共实例，提交时由宿主再核对全组容量和绑定。
    for(const auto& [id,mount]:world.directory().mounts()){
        if(mount.universe_id!=b.address.universe_id||id==b.address.instance_id)continue;
        const auto dest=world.destination(mount.universe_id,0,id,me.player);
        if(!dest)continue;
        out.push_back({"队伍","带队前往"+place(world.directory(),id),roster+"全员同时换场，名额不足时全队留在原地。",
            selection(105,id,me.revision),true,[target=*dest,revision=me.revision](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().travel_party(who,revision,target).has_value();
            }});
    }
}

void contact(Operations& out,const WorldServices::ContactView& person){
    using Contact=WorldServices::Contact;
    const auto name="玩家 "+std::to_string(person.player);
    auto action=[&](uint64_t code,Contact kind,const std::string& title,const std::string& detail,bool confirm=false){
        out.push_back({"联系人",title+" · "+name,detail,{code,person.player},confirm,
            [target=person.player,kind](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().contact(who,target,kind);
            }});
    };
    if(person.blocked){
        action(115,Contact::unblock,"解除屏蔽","解除屏蔽不会自动恢复好友关系。");
        return;
    }
    if(person.friends){
        out.push_back({"联系人","好友 · "+name,person.together?"与你在同一实例。":"当前不在同一实例。",{},false,{}});
        action(113,Contact::remove,"删除好友","解除双方的好友关系。",true);
    }else if(person.received){
        action(111,Contact::accept,"同意好友申请",name+" 希望与你成为好友。");
        action(112,Contact::decline,"拒绝好友申请","取消这次好友申请。");
    }else if(person.sent){
        out.push_back({"联系人","已申请 · "+name,"等待对方确认好友申请。",{},false,{}});
    }else if(person.can_invite)action(110,Contact::request,"申请好友","向同场玩家发送好友申请。");
    action(114,Contact::block,"屏蔽","移除好友关系、好友申请和待处理的组队邀请。已加入的队伍不变。",true);
}
}

void party_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    const auto& services=world.services();
    const auto me=services.membership(b.player_id);
    if(!me)return;
    team(out,world,b,*me);
    const auto people=services.contacts(b);
    if(people.empty())out.push_back({"联系人","暂无联系人","与其他玩家在同一实例会合后可以申请好友。",{},false,{}});
    for(const auto& person:people){
        contact(out,person);
        if(me->party!=b.player_id||!person.together||!person.can_invite)continue;
        const auto target=person.player;
        const auto pending=services.party_invitation(target);
        const auto name="玩家 "+std::to_string(target);
        if(pending==b.player_id)out.push_back({"队伍","已邀请 "+name,"等待对方确认入队。",{},false,{}});
        else if(!pending&&!services.membership(target)->party){
            out.push_back({"队伍","邀请 "+name,"向同场玩家发送入队邀请。",selection(101,target,me->revision),false,
                [target](GameHost& host,const InstanceBinding& who,uint64_t){return host.services().invite_member(who,target);}});
        }
    }
}
}
