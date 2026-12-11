#pragma once
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/economy_system.hpp"
#include "nautilus/actor/actor_runtime.hpp"
#include <optional>
namespace nautilus {
// 稳定的角色资产句柄不含场景和控制者。移动时只转移此句柄，物品与钱包实例保持不变。
struct CharacterHandle {
    ActorId actor=0;
    uint64_t wallet=0;
    uint32_t collection_mask=0;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
};
// 单进程权威角色域，可在没有星球、宇宙与在线连接时创建、恢复及保存角色。
class CharacterDomain {
public:
    explicit CharacterDomain(const std::filesystem::path& root,const std::string& generation={});
    CharacterDomain(const CharacterDomain&)=delete;
    CharacterDomain& operator=(const CharacterDomain&)=delete;
    std::optional<CharacterHandle> create(const CharacterData* saved=nullptr,bool starter=true);
    void destroy(CharacterHandle handle);
    CharacterData capture(const CharacterHandle& handle)const;
    bool grant_starter_items(ActorId actor){return inventory_.grant_starter_items(actor);}
    bool equip_starter_main_hand(ActorId actor){return inventory_.equip_starter_main_hand(actor);}
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    void set_creation_profile(Config profile){profile_=std::move(profile);}
    gamekit::character::CharacterManager& characters()noexcept{return characters_;}
    auto inventory_storage()const noexcept{return inventory_.storage();}
    auto economy_storage()const noexcept{return economy_.storage();}
private:
    Config profile_;
    gamekit::character::CharacterManager characters_;
    InventorySystem inventory_{characters_,profile_};
    EconomySystem economy_;
};
}
