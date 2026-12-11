#pragma once
#include "nautilus/nautilus_api.h"
#include <map>
#include <cstdint>
namespace nautilus {
// 独立组织关系：每个玩家最多加入一个组织，资产引用组织 ID 而非建造者。
// 组织 ID 使用创始玩家 ID（当前不支持解散/更换创始者，因此不会重用）。
struct OrganizationMember {uint64_t organization=0;uint32_t rights=0;};
class OrganizationDirectory {
public:
    uint64_t membership(uint64_t player)const noexcept{
        const auto it=members_.find(player);return it==members_.end()?0:it->second.organization;
    }
    uint32_t permissions(uint64_t org,uint64_t player)const noexcept{
        const auto it=members_.find(player);
        return it!=members_.end()&&it->second.organization==org?it->second.rights:0;
    }
    uint64_t invitation(uint64_t player)const noexcept{
        const auto it=invites_.find(player);return it==invites_.end()?0:it->second;
    }
    bool contains(uint64_t org)const noexcept{return leaders_.contains(org);}
    bool leader(uint64_t player)const noexcept{return player&&leaders_.contains(player);}
    bool create(uint64_t player){
        if(!player||membership(player)||contains(player))return false;
        auto [it,inserted]=leaders_.emplace(player,player);if(!inserted)return false;
        try{if(!members_.emplace(player,OrganizationMember{player,NAUTILUS_ASSET_ALL}).second){leaders_.erase(it);return false;}}
        catch(...){leaders_.erase(it);throw;}
        invites_.erase(player);return true;
    }
    bool invite(uint64_t player,uint64_t target){
        if(!leader(player)||!target||membership(target)||invites_.contains(target))return false;
        return invites_.emplace(target,player).second;
    }
    bool accept(uint64_t player,uint64_t org){
        if(!player||!contains(org)||membership(player)||invitation(player)!=org)return false;
        if(!members_.emplace(player,OrganizationMember{org,NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_DEPOSIT|NAUTILUS_ASSET_USE|NAUTILUS_ASSET_CLAIM}).second)return false;
        invites_.erase(player);return true;
    }
    bool leave(uint64_t player){
        if(leader(player))return false;
        return members_.erase(player)!=0;
    }
    bool role(uint64_t player,uint64_t target,uint32_t rights){
        if(!leader(player)||target==player||rights&~NAUTILUS_ASSET_ALL)return false;
        const auto it=members_.find(target);
        if(it==members_.end()||it->second.organization!=player)return false;
        if(rights)it->second.rights=rights;else members_.erase(it);
        return true;
    }
    bool references(uint64_t player)const noexcept{return members_.contains(player)||invites_.contains(player);}
    const auto& leaders()const noexcept{return leaders_;}
    const auto& members()const noexcept{return members_;}
    const auto& invites()const noexcept{return invites_;}
    // 仅存档恢复使用，先恢复组织，再恢复成员角色与未接受邀请。
    bool restore_member(uint64_t player,uint64_t org,uint32_t rights){
        if(!player||!contains(org)||!rights||(rights&~NAUTILUS_ASSET_ALL))return false;
        if(player==org)return rights==NAUTILUS_ASSET_ALL&&membership(player)==org;
        return members_.emplace(player,OrganizationMember{org,rights}).second;
    }
private:
    std::map<uint64_t,uint64_t> leaders_,invites_;
    std::map<uint64_t,OrganizationMember> members_;
};
}
