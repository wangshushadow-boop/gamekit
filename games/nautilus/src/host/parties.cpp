#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
std::optional<WorldServices::Membership> WorldServices::membership(uint64_t player)const{
    if(!host_.directory_.players().contains(player))return {};
    return social_.membership_view(player,host_.organizations());
}
std::vector<WorldServices::ContactView> WorldServices::contacts(const InstanceBinding& who)const{
    std::vector<ContactView> result;
    if(!host_.current(who))return result;
    const auto self=who.player_id;
    for(const auto& [id,player]:host_.directory_.players()){
        if(id==self)continue;
        const auto online=host_.online_.find(id);
        const bool together=online!=host_.online_.end()&&online->second.address==who.address;
        const bool friends=social_.are_friends(self,id),blocked=social_.has_blocked(self,id);
        const bool received=social_.has_request(id,self),sent=social_.has_request(self,id);
        // 异地只保留自己的联系人与待办，不发布对方位置或屏蔽记录。
        if(together||friends||blocked||received||sent)
            result.push_back({id,together,friends,received,sent,blocked,social_.can_invite(self,id)});
    }
    return result;
}
bool WorldServices::contact(const InstanceBinding& who,uint64_t target,Contact action){
    if(!host_.current(who))return false;
    const auto player=who.player_id;
    switch(action){
        case Contact::request:return social_.request_friendship(host_.directory_,player,target);
        case Contact::accept:return social_.accept_request(player,target);
        case Contact::decline:return social_.reject_request(player,target);
        case Contact::remove:return social_.remove_friend(player,target);
        case Contact::block:return social_.block(host_.directory_,player,target);
        case Contact::unblock:return social_.unblock(player,target);
    }
    return false;
}
bool WorldServices::create_party(const InstanceBinding& leader){
    return host_.current(leader)&&!warfare_.active_for(leader.player_id)&&social_.create_party(host_.directory_,leader.player_id);
}
bool WorldServices::invite_member(const InstanceBinding& leader,uint64_t target){
    return host_.current(leader)&&social_.invite(host_.directory_,leader.player_id,target);
}
bool WorldServices::join_party(const InstanceBinding& member,uint64_t party){
    return host_.current(member)&&!warfare_.active_for(member.player_id)&&social_.join(member.player_id,party);
}
bool WorldServices::decline_party(const InstanceBinding& member,uint64_t party){
    return host_.current(member)&&social_.decline(member.player_id,party);
}
bool WorldServices::leave_party(const InstanceBinding& member){
    if(!host_.current(member)||warfare_.active_for(member.player_id))return false;
    // 队长离队会解散全队，不能因此改变已开战成员的阵营。
    for(auto id:social_.party_members(member.player_id))if(warfare_.active_for(id))return false;
    return social_.leave(member.player_id);
}

std::optional<std::vector<InstanceBinding>> WorldServices::travel_party(
    const InstanceBinding& leader,uint64_t membership_revision,InstanceAddress destination){
    const auto view=membership(leader.player_id);
    if(!view||view->party!=leader.player_id||view->revision!=membership_revision||!host_.current(leader))return {};
    // 按本次队伍版本解析全部会话，缺席或成员已分线时整组留在原地。
    std::vector<InstanceBinding> members;
    for(auto id:social_.party_members(view->party)){
        const auto current=host_.online_.find(id);
        if(current==host_.online_.end()||current->second.address!=leader.address)return {};
        members.push_back(current->second);
    }
    return host_.move_group(members,destination);
}
}
