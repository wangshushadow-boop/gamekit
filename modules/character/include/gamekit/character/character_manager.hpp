#pragma once
#include "character_types.hpp"
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gamekit::character {

// 玩家和 NPC 使用同一管理器；调用者负责串行调用。
class CharacterManager {
public:
    CharacterError replace_template(CharacterDefinition definition,bool validate_only);
    CharacterError register_template(CharacterDefinition definition);
    // 宿主指定运行实体编号；允许在不同角色域中按原编号恢复。
    Result<CharacterId> create_with_id(CharacterId id, std::string_view definition_id,
                                       std::string_view faction = {}, Transform transform = {});
    Result<CharacterId> create(std::string_view definition_id,
                               std::string_view faction = {}, Transform transform = {});
    Result<std::vector<CharacterId>> create_batch(std::string_view definition_id, std::size_t count);
    CharacterError destroy(CharacterId id);
    // 组合模块独占绑定，绑定期间禁止销毁。
    CharacterError claim(CharacterId id);
    void release_claim(CharacterId id) noexcept;
    Result<CharacterSnapshot> get_snapshot(CharacterId id) const;
    std::vector<Result<CharacterSnapshot>> get_snapshots(std::span<const CharacterId> ids) const;
    CharacterError set_modifier(CharacterId id, Modifier modifier);
    // 一次替换同一来源的全部修正；只重新计算和夹紧一次。
    CharacterError replace_modifiers(CharacterId id, std::string_view source_id,
                                     std::span<const Modifier> modifiers);
    struct ModifierUpdate {CharacterId id;std::string source;std::vector<Modifier> modifiers;};
    CharacterError replace_modifiers_batch(std::span<const ModifierUpdate> updates,bool validate_only);
    CharacterError remove_modifiers(CharacterId id, std::string_view source_id);
    Result<ResourceChange> apply_resource_delta(CharacterId id,std::string_view key,float delta);
    CharacterError set_level(CharacterId id,uint32_t level);
    struct Snapshot {
        CharacterId id;
        std::string definition_id,faction;
        Transform transform;
        uint32_t level;
        Attributes resources;
        std::vector<Modifier> modifiers;
    };
    Result<Snapshot> capture(CharacterId id) const;
    [[nodiscard]] bool restore(const Snapshot& saved,CharacterError* error=nullptr);
    CharacterError set_transform(CharacterId id, Transform transform);
    std::size_t size() const noexcept { return states_.size(); }

    CharacterManager() = default;
    CharacterManager(const CharacterManager&) = delete;
    CharacterManager& operator=(const CharacterManager&) = delete;

private:
    struct CharacterState {
        CharacterId id;
        const CharacterDefinition* definition; // unordered_map 元素地址在 rehash 后仍有效
        std::string faction;
        Transform transform;
        Attributes base_attributes,effective_attributes,resources;
        uint32_t level=1;
        bool alive()const;
        std::vector<Modifier> modifiers;
        bool claimed = false;
    };
    CharacterState* find(CharacterId id);
    const CharacterState* find(CharacterId id) const;
    static CharacterError recalculate(CharacterState&,const CharacterDefinition&);
    CharacterError update_modifiers(CharacterState& state, std::vector<Modifier> modifiers);
    std::unordered_map<std::string, CharacterDefinition> definitions_;
    std::vector<CharacterState> states_; // 连续实例存储，删除采用 swap-remove
    std::unordered_map<CharacterId, std::size_t> indices_;
    CharacterId next_id_ = 1;
};
}
