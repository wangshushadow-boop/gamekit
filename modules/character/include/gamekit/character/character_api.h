#ifndef GAMEKIT_CHARACTER_API_H
#define GAMEKIT_CHARACTER_API_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 跨引擎 C ABI。句柄由 create_context 创建、destroy_context 释放。 */
typedef struct character_context character_context;
typedef uint64_t character_id;
typedef int32_t character_error;
enum {
    CHARACTER_OK = 0, CHARACTER_INVALID_ID = 1, CHARACTER_UNKNOWN_TEMPLATE = 2,
    CHARACTER_INVALID_ARGUMENT = 3, CHARACTER_DUPLICATE_TEMPLATE = 4,
    CHARACTER_ID_EXHAUSTED = 5, CHARACTER_INVALID_STATE = 6,
    CHARACTER_PARSE_ERROR = 7, CHARACTER_IO_ERROR = 8, CHARACTER_INTERNAL_ERROR = 9
};
enum {
    CHARACTER_MAX_HEALTH = 0, CHARACTER_MAX_STAMINA = 1, CHARACTER_ATTACK = 2,
    CHARACTER_DEFENSE = 3, CHARACTER_MOVEMENT_SPEED_MPS = 4
};
enum { CHARACTER_ADD = 0, CHARACTER_MULTIPLY = 1 };

typedef struct character_attributes {
    float max_health, max_stamina, attack, defense, movement_speed_mps;
} character_attributes;

typedef struct character_transform {
    float x, y, z, yaw_rad; /* 米、弧度；右手系 Y 向上 */
} character_transform;

/* 固定 80 字节数值快照；不含指针、STL 或字符串。 */
typedef struct character_snapshot {
    character_id id;
    character_transform transform;
    character_attributes base_attributes;
    character_attributes effective_attributes;
    float health, stamina;
    uint32_t alive;
    character_error error; /* 无效 ID 时仅 id 和 error 有意义 */
} character_snapshot;

character_context* character_create_context(void);
void character_destroy_context(character_context* context);

/* UTF-8 文件路径、模板 ID、阵营及来源 ID；字符串仅在调用期间使用。 */
character_error character_load_template(character_context* context, const char* path);
character_error character_create(character_context* context, const char* definition_id,
    const char* faction, float x, float y, float z, float yaw_rad, character_id* out_id);
character_error character_create_batch(character_context* context, const char* definition_id,
    uint32_t count, character_id* out_ids);
character_error character_destroy(character_context* context, character_id id);
uint64_t character_get_count(const character_context* context);
uint32_t character_get_snapshot_stride(void);

/* 调用者提供 count 个 ID 与 count 个快照空间；顺序一致，单项错误见 error。 */
character_error character_get_snapshots(const character_context* context,
    const character_id* ids, uint32_t count, character_snapshot* out_snapshots);
character_error character_apply_health_delta(character_context* context,
    character_id id, float delta, uint32_t* out_died);
character_error character_apply_stamina_delta(character_context* context, character_id id, float delta);
character_error character_set_modifier(character_context* context, character_id id,
    const char* source_id, uint32_t attribute, uint32_t operation, float value);
character_error character_remove_modifiers(character_context* context, character_id id, const char* source_id);
character_error character_set_transform(character_context* context, character_id id,
    float x, float y, float z, float yaw_rad);

#ifdef __cplusplus
}
// C++ 组合模块借用现有 Context 的管理器；Context 必须仍然存活。
namespace gamekit::character {
class CharacterManager;
CharacterManager* context_manager(::character_context* context) noexcept;
}
#endif
#endif
