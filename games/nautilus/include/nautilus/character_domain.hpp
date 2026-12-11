#pragma once
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/economy_system.hpp"
#include "nautilus/actor/actor_runtime.hpp"
#include <optional>
#include <map>
namespace nautilus {
// 单进程权威角色域，可在没有星球、宇宙与在线连接时创建、恢复及保存角色。
class CharacterDomain {
public:
    explicit CharacterDomain(const std::filesystem::path& root,const std::string& generation={});
    CharacterDomain(const CharacterDomain&)=delete;
    CharacterDomain& operator=(const CharacterDomain&)=delete;
    bool create(uint64_t id,const CharacterData* saved=nullptr,bool starter=true);
    bool destroy(uint64_t id);
    CharacterState* find(uint64_t id)noexcept;
    const CharacterState* find(uint64_t id)const noexcept;
    CharacterData capture(uint64_t id)const;
    ActorId renew_body(uint64_t id);
    bool claim_residence(uint64_t id,const void* scene);
    bool release_residence(uint64_t id,const void* scene)noexcept;
    bool transfer_residence(uint64_t id,const void* from,const void* to)noexcept;
    bool resident(uint64_t id)const noexcept{return residents_.contains(id);}
    bool grant_starter_items(ActorId actor){return inventory_.grant_starter_items(actor);}
    bool equip_starter_main_hand(ActorId actor){return inventory_.equip_starter_main_hand(actor);}
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    void set_creation_profile(Config profile){profile_=std::move(profile);}
    gamekit::character::CharacterManager& characters()noexcept{return characters_;}
    auto inventory_storage()const noexcept{return inventory_.storage();}
    auto economy_storage()const noexcept{return economy_.storage();}
private:
    void release_assets(CharacterState& state);
    Config profile_;
    gamekit::character::CharacterManager characters_;
    InventorySystem inventory_{characters_,profile_};
    EconomySystem economy_;
    std::map<uint64_t,CharacterState> records_;
    std::map<uint64_t,const void*> residents_; // 独占运行实例租约，避免重复挂载
};
}
