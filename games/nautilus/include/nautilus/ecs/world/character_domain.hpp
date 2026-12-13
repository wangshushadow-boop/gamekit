#pragma once
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/systems/economy_system.hpp"
#include "nautilus/ecs/systems/quest_system.hpp"
#include "nautilus/ecs/components/character.hpp"
#include "nautilus/ecs/components/actor_profile.hpp"
#include <optional>
#include <map>
namespace nautilus {
struct ConfigChange;
using ItemIds=std::shared_ptr<gamekit::inventory::ItemIdSequence>;
struct AssetChange {uint64_t character;AssetWriteScope scope;std::string request;};
// 一个独立的角色域只服务于一个场景或未驻留角色，绝不外借可写存储。
class CharacterDomain {
public:
    explicit CharacterDomain(const std::filesystem::path& root,Config profile,ItemIds ids);
    CharacterDomain(const CharacterDomain&)=delete;
    CharacterDomain& operator=(const CharacterDomain&)=delete;
    bool create(uint64_t id,EntityId entity,const CharacterData* saved=nullptr,bool starter=true);
    bool destroy(uint64_t id);
    CharacterState* find(uint64_t id)noexcept;
    const CharacterState* find(uint64_t id)const noexcept;
    CharacterData capture(uint64_t id)const;
    const ActorProfile& profile(const std::string& id)const{return profiles_.at(id);}
    void renew_body(const CharacterState& character,EntityId actor);
    bool valid_item(std::string_view id)const{return inventory_.valid_item(id);}
    bool tradable_stack(std::string_view id)const{return inventory_.tradable_stack(id);}
    std::string item_display_name(std::string_view id)const{return inventory_.item_display_name(id);}
    std::vector<std::string> trade_goods()const;
    bool contains_item(uint64_t id)const noexcept{return inventory_.contains_item(id);}
    bool grant_starter_items(uint64_t id);
    bool grant_item(uint64_t id,std::string_view definition,uint32_t count);
    bool grant_gold(uint64_t id,uint64_t count);
    bool settle_gold(uint64_t id,uint64_t expected,uint64_t next);
    bool deliver(uint64_t seller,uint64_t buyer,business::simulation::items::Material material,
                 const gamekit::inventory::Commit& settle);
    std::optional<business::simulation::items::InventoryView> inventory_view(uint64_t id)const;
    bool consume(uint64_t id,std::span<const business::simulation::items::Material> materials,
                 const gamekit::inventory::Commit& commit);
    bool set_health(EntityId entity,double hp);
    auto attributes(EntityId entity)const{return characters_.get_snapshot(entity);}
    auto quest_requirements()const{return quests_.requirements();}
    std::vector<AssetChange> observe(const std::function<void()>& execute);
    void apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only);
    void set_creation_profile(Config profile){profile_=std::move(profile);}
private:
    friend class SurfaceScene;
    void settle_quests();
    void release_assets(CharacterState& state);
    Config profile_;
    double max_alert_range_m_=0;
    std::string player_definition_id_;
    std::map<std::string,ActorProfile> profiles_;
    gamekit::character::CharacterManager characters_;
    InventorySystem inventory_;
    EconomySystem economy_;
    QuestSystem quests_;
    std::vector<AssetChange>* observed_=nullptr;
    std::map<uint64_t,CharacterState> records_;
};
}
