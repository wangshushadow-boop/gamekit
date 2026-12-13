#pragma once

#include "gamekit/mail/mail.hpp"
#include "gamekit/organization/organization.hpp"
#include "gamekit/reputation/reputation.hpp"
#include "gamekit/social/social.hpp"
#include <functional>

namespace YAML { class Node; }
namespace nautilus { class WorldDirectory; }

namespace nautilus::business::community::social {

struct MembershipView {
    uint64_t player,party,guild,revision;
    uint32_t role;
    bool operator==(const MembershipView&)const=default;
};

class Service {
public:
    // 队长编号就是队号，队长离开时解散临时队伍。公会成员和职级只从宿主读取。
    MembershipView membership_view(uint64_t player,const gamekit::organization::OrganizationManager&)const noexcept;
    std::vector<uint64_t> party_members(uint64_t party)const;
    uint64_t party_invitation(uint64_t player)const noexcept{
        const auto* invite=parties_.invitation(player);
        return invite?invite->organization:0;
    }
    bool create_party(const WorldDirectory&,uint64_t leader);
    bool invite(const WorldDirectory&,uint64_t leader,uint64_t target);
    bool join(uint64_t player,uint64_t party);
    bool decline(uint64_t player,uint64_t party);
    bool leave(uint64_t player);
    // 宿主发布公会变更前推进共同版本，已生成的队伍计划需重新校验。
    bool organization_changed()noexcept;

    bool can_invite(uint64_t sender,uint64_t recipient)const noexcept;
    bool has_request(uint64_t sender,uint64_t recipient)const noexcept{return graph_.has_request(sender,recipient);}
    bool request_friendship(const WorldDirectory&,uint64_t sender,uint64_t recipient);
    bool accept_request(uint64_t recipient,uint64_t sender){return graph_.accept_request(recipient,sender);}
    bool reject_request(uint64_t recipient,uint64_t sender){return graph_.reject_request(recipient,sender);}
    bool remove_friend(uint64_t player,uint64_t other){return graph_.remove_friend(player,other);}
    bool are_friends(uint64_t player,uint64_t other)const{return graph_.are_friends(player,other);}
    bool block(const WorldDirectory&,uint64_t player,uint64_t other);
    bool unblock(uint64_t player,uint64_t other){return graph_.unblock(player,other);}
    bool has_blocked(uint64_t player,uint64_t other)const{return graph_.has_blocked(player,other);}
    bool adjust_affinity(const WorldDirectory&,uint64_t player,uint64_t other,int64_t delta);
    int64_t affinity(uint64_t player,uint64_t other)const;

    // 邮件编号关联宿主交付记录。资产域一次交付成功后才标记已领。
    bool deliver(const WorldDirectory&,uint64_t mail,uint64_t recipient,bool has_attachment);
    auto inbox(uint64_t player)const{return mailbox_.inbox(player);}
    auto messages()const{return mailbox_.capture().messages;}
    gamekit::mail::ClaimResult claim(uint64_t mail,uint64_t recipient,const gamekit::mail::GrantAttachment& grant){
        return mailbox_.claim(mail,recipient,grant);
    }

    YAML::Node save()const;
    bool restore(const YAML::Node&);
    bool valid_for(const WorldDirectory&)const;
    bool references(uint64_t player)const;

private:
    bool players_match(const std::function<bool(uint64_t)>& predicate)const;
    uint64_t revision_=1;
    gamekit::organization::OrganizationManager parties_{{1,2,{1,2}}};
    gamekit::social::SocialGraph graph_;
    std::map<gamekit::social::PlayerPair,gamekit::reputation::Reputation> affinities_;
    gamekit::mail::Mailbox mailbox_;
};

} // namespace nautilus::business::community::social
