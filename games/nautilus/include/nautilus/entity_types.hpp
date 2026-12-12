#pragma once
#include <cstdint>
namespace nautilus {
using EntityId=uint64_t;
inline constexpr EntityId max_entity_id=(1ULL<<53)-1;
enum class EntityKind:uint8_t {character,npc,monster,animal,resource,bush,building,projectile,drop};
struct SpawnIdentity {
    EntityId id;
    EntityKind kind;
};
struct EntityRecord {
    EntityKind kind;
    // 实例编号在整个世界内唯一。0 只用于离场角色，控制者和资产所有者不参与写权判定。
    uint64_t instance_id;
    bool operator==(const EntityRecord&)const=default;
};
}
