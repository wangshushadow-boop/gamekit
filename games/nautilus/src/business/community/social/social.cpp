#include "nautilus/business/community/social.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus::business::community::social {
namespace org=gamekit::organization;
using gamekit::social::PlayerPair;

namespace {
const gamekit::reputation::Rules affinity_rules{INT64_MIN,INT64_MAX};

bool known_pair(const WorldDirectory& directory,uint64_t a,uint64_t b){
    return a!=b&&directory.players().contains(a)&&directory.players().contains(b);
}

bool blocked(const gamekit::social::SocialGraph& graph,uint64_t a,uint64_t b){
    return graph.has_blocked(a,b)||graph.has_blocked(b,a);
}
}

MembershipView Service::membership_view(uint64_t player,const org::OrganizationManager& guilds)const noexcept{
    const auto* party=parties_.membership(player);
    const auto* guild=guilds.membership(player);
    return {player,party?party->organization:0,guild?guild->organization:0,revision_,guild?guild->role:0};
}

std::vector<uint64_t> Service::party_members(uint64_t party)const{
    std::vector<uint64_t> result;
    for(const auto& [player,member]:parties_.capture().members)
        if(member.organization==party)result.push_back(player);
    return result;
}

bool Service::organization_changed()noexcept{
    if(revision_>=UINT64_MAX-1)return false;
    ++revision_;
    return true;
}

bool Service::create_party(const WorldDirectory& directory,uint64_t leader){
    if(revision_>=UINT64_MAX-1||!directory.players().contains(leader))return false;
    return parties_.create(leader,leader)==org::Error::none&&organization_changed();
}

bool Service::can_invite(uint64_t sender,uint64_t recipient)const noexcept{
    return sender&&recipient&&sender!=recipient&&!blocked(graph_,sender,recipient);
}

bool Service::invite(const WorldDirectory& directory,uint64_t leader,uint64_t target){
    return known_pair(directory,leader,target)&&can_invite(leader,target)&&
        parties_.invite(leader,target)==org::Error::none;
}

bool Service::join(uint64_t player,uint64_t party){
    if(revision_>=UINT64_MAX-1||!can_invite(party,player))return false;
    return parties_.accept(player,party)==org::Error::none&&organization_changed();
}

bool Service::decline(uint64_t player,uint64_t party){
    return parties_.decline(player,party)==org::Error::none;
}

bool Service::leave(uint64_t player){
    if(revision_>=UINT64_MAX-1)return false;
    const auto result=parties_.leader(player)?parties_.disband(player):parties_.leave(player);
    return result==org::Error::none&&organization_changed();
}

bool Service::request_friendship(const WorldDirectory& directory,uint64_t sender,uint64_t recipient){
    return known_pair(directory,sender,recipient)&&graph_.request_friendship(sender,recipient);
}

bool Service::block(const WorldDirectory& directory,uint64_t player,uint64_t other){
    if(!known_pair(directory,player,other)||!graph_.block(player,other))return false;
    // 屏蔽撤销双方未接受的邀请，已入队的成员仍需主动离队。
    decline(player,other);
    decline(other,player);
    return true;
}

bool Service::adjust_affinity(const WorldDirectory& directory,uint64_t player,uint64_t other,int64_t delta){
    if(!known_pair(directory,player,other)||!delta)return false;
    const auto it=affinities_.try_emplace(PlayerPair{player,other},affinity_rules).first;
    if(!it->second.adjust(delta).after)affinities_.erase(it);
    return true;
}

int64_t Service::affinity(uint64_t player,uint64_t other)const{
    const auto it=affinities_.find({player,other});
    return it==affinities_.end()?0:it->second.score();
}

bool Service::deliver(const WorldDirectory& directory,uint64_t mail,uint64_t recipient,bool has_attachment){
    return directory.players().contains(recipient)&&mailbox_.deliver(mail,recipient,has_attachment);
}

bool Service::players_match(const std::function<bool(uint64_t)>& predicate)const{
    const auto parties=parties_.capture();
    for(const auto& [player,member]:parties.members)if(!predicate(player))return false;
    for(const auto& [player,invite]:parties.invitations)if(!predicate(player))return false;
    const auto graph=graph_.capture();
    for(const auto* pairs:{&graph.requests,&graph.friendships,&graph.blocks})
        for(const auto& [a,b]:*pairs)if(!predicate(a)||!predicate(b))return false;
    for(const auto& [pair,score]:affinities_)if(!predicate(pair.first)||!predicate(pair.second))return false;
    for(const auto& [id,mail]:mailbox_.capture().messages)if(!predicate(mail.recipient))return false;
    return true;
}

bool Service::valid_for(const WorldDirectory& directory)const{
    return players_match([&](uint64_t id){return directory.players().contains(id);});
}

bool Service::references(uint64_t player)const{
    return !players_match([player](uint64_t id){return id!=player;});
}

YAML::Node Service::save()const{
    YAML::Node result;
    result["revision"]=revision_;
    const auto graph=graph_.capture();
    result["requests"]=graph.requests;
    result["friendships"]=graph.friendships;
    result["blocks"]=graph.blocks;
    const auto parties=parties_.capture();
    std::vector<PlayerPair> members,invitations;
    for(const auto& [player,member]:parties.members)members.emplace_back(player,member.organization);
    for(const auto& [player,invite]:parties.invitations)invitations.emplace_back(player,invite.organization);
    result["members"]=members;
    result["invitations"]=invitations;
    YAML::Node affinities(YAML::NodeType::Sequence),messages(YAML::NodeType::Sequence);
    for(const auto& [pair,score]:affinities_){
        YAML::Node row;
        row["pair"]=pair;
        row["score"]=score.score();
        affinities.push_back(row);
    }
    for(const auto& [id,mail]:mailbox_.capture().messages){
        YAML::Node row;
        row["id"]=id;
        row["recipient"]=mail.recipient;
        row["attachment"]=static_cast<unsigned>(mail.attachment);
        messages.push_back(row);
    }
    result["affinities"]=affinities;
    result["mail"]=messages;
    return result;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsMap()||rows.size()!=8)return false;
    Service candidate;
    gamekit::mail::MailSnapshot messages;
    try{
        candidate.revision_=rows["revision"].as<uint64_t>();
        if(!candidate.revision_||candidate.revision_==UINT64_MAX)return false;
        using Pairs=std::vector<PlayerPair>;
        if(!candidate.graph_.restore({rows["requests"].as<Pairs>(),rows["friendships"].as<Pairs>(),
                                     rows["blocks"].as<Pairs>()}))return false;
        org::OrganizationSnapshot parties;
        for(const auto& [player,party]:rows["members"].as<Pairs>()){
            if(player==party)parties.leaders.emplace(party,player);
            const org::Membership member{party,player==party?1u:2u};
            if(!parties.members.emplace(player,member).second)return false;
        }
        for(const auto& [player,party]:rows["invitations"].as<Pairs>()){
            if(!candidate.can_invite(party,player)||!parties.invitations.emplace(player,org::Invitation{party}).second)
                return false;
        }
        if(candidate.revision_<=parties.members.size()||!candidate.parties_.restore(std::move(parties)))return false;
        if(!rows["affinities"].IsSequence()||!rows["mail"].IsSequence())return false;
        for(const auto& row:rows["affinities"]){
            if(!row.IsMap()||row.size()!=2)return false;
            const auto pair=row["pair"].as<PlayerPair>();
            const auto score=row["score"].as<int64_t>();
            if(!pair.first||!pair.second||pair.first==pair.second||!score||
               !candidate.affinities_.try_emplace(pair,affinity_rules,score).second)return false;
        }
        for(const auto& row:rows["mail"]){
            if(!row.IsMap()||row.size()!=3)return false;
            const auto status=row["attachment"].as<unsigned>();
            if(status>static_cast<unsigned>(gamekit::mail::Attachment::claimed))return false;
            const gamekit::mail::Delivery mail{row["recipient"].as<uint64_t>(),static_cast<gamekit::mail::Attachment>(status)};
            if(!messages.messages.emplace(row["id"].as<uint64_t>(),mail).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    // 最后让当前邮箱拒绝领取回调内的重入恢复，失败时保留全部原状态。
    if(!mailbox_.restore(std::move(messages)))return false;
    revision_=candidate.revision_;
    graph_=std::move(candidate.graph_);
    parties_=std::move(candidate.parties_);
    affinities_=std::move(candidate.affinities_);
    return true;
}

} // namespace nautilus::business::community::social
