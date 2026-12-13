#pragma once
#include "definition.hpp"
#include "modifiers.hpp"
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gamekit::character {
// 查询结果包含派生值，与持久化快照分开。
struct CharacterSnapshot {
    CharacterId id=0;
    std::string definition_id,name,faction;
    Attributes base_attributes,effective_attributes,resources;
    std::uint32_t level=1;
    bool alive=false;
};

class CharacterManager {
public:
    CharacterManager()=default;
    CharacterManager(const CharacterManager&)=delete;
    CharacterManager& operator=(const CharacterManager&)=delete;

    CharacterError register_template(CharacterDefinition definition);
    [[nodiscard]] Result<CharacterDefinition> config(std::string_view id) const;
    [[nodiscard]] CharacterError validate_config(const CharacterDefinition& definition) const;
    [[nodiscard]] CharacterError apply_config(CharacterDefinition definition);
    CharacterError create(CharacterId id,std::string_view definition_id,std::string_view faction={});
    CharacterError create_batch(std::span<const CharacterId> ids,std::string_view definition_id,
                                std::string_view faction={});
    CharacterError destroy(CharacterId id);
    std::size_t size() const noexcept {return states_.size();}

    // 组合层独占绑定，绑定期间禁止销毁。
    CharacterError claim(CharacterId id);
    void release_claim(CharacterId id) noexcept;
    Result<CharacterSnapshot> get_snapshot(CharacterId id) const;
    std::vector<Result<CharacterSnapshot>> get_snapshots(std::span<const CharacterId> ids) const;

    CharacterError set_level(CharacterId id,std::uint32_t level);
    CharacterError set_modifier(CharacterId id,Modifier modifier);
    CharacterError replace_modifiers(CharacterId id,std::string_view source_id,std::span<const Modifier> modifiers);
    CharacterError replace_modifiers_batch(std::span<const ModifierUpdate> updates,bool validate_only);
    CharacterError remove_modifiers(CharacterId id,std::string_view source_id);
    Result<ResourceChange> apply_resource_delta(CharacterId id,std::string_view key,float delta);

    struct Snapshot {
        CharacterId id=0;
        std::string definition_id,faction;
        std::uint32_t level=1;
        Attributes resources;
        std::vector<Modifier> modifiers;
    };
    Result<Snapshot> capture(CharacterId id) const;
    [[nodiscard]] bool restore(const Snapshot& saved,CharacterError* error=nullptr);

private:
    struct CharacterState {
        CharacterId id;
        const CharacterDefinition* definition; // 模板不删除，哈希表扩容不改变元素地址。
        std::string faction;
        Attributes base_attributes,effective_attributes,resources;
        std::uint32_t level=1;
        std::vector<Modifier> modifiers;
        bool claimed=false;
    };

    CharacterState* find(CharacterId id);
    const CharacterState* find(CharacterId id) const;
    CharacterError insert(CharacterState state);
    CharacterError prepare_config(const CharacterDefinition& definition,std::vector<CharacterState>* pending) const;
    static CharacterError recalculate(CharacterState& state,const CharacterDefinition& definition);
    static CharacterError commit(CharacterState& state,CharacterState next);

    std::unordered_map<std::string,CharacterDefinition> definitions_;
    std::vector<CharacterState> states_;
    std::unordered_map<CharacterId,std::size_t> indices_;
};
}
