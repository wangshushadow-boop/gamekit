#ifndef GAMEKIT_COMBAT_API_H
#define GAMEKIT_COMBAT_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t combat_error;
enum { COMBAT_OK = 0, COMBAT_INVALID_ARGUMENT = 1, COMBAT_OVERFLOW = 6 };
enum { COMBAT_ATTACK_MINUS_DEFENSE=0, COMBAT_ARMOR_RATIO=1 };
enum { COMBAT_HIT_GEOMETRY=0, COMBAT_HIT_EXTERNAL=1 };

/* 配置值可复制并由调用方按本次攻击调整，不保存角色数据。 */
enum { COMBAT_CHECK_HIT=1, COMBAT_SCALE_DAMAGE=2, COMBAT_CRITICAL=4,
       COMBAT_OFFENSE_ALL=7 };
enum { COMBAT_ARMOR=1, COMBAT_RESISTANCE=2, COMBAT_BLOCK=3 };
typedef struct combat_rule {
    uint32_t defense_rule;
    float armor_scale; /* 比例减伤公式的正数常量 */
    float range_m, half_angle_deg;
    float hit_probability, damage_multiplier, critical_rate, critical_multiplier;
    uint32_t stages; /* 命中、伤害倍率和暴击独立开关 */
    uint32_t mitigation[3]; /* 按顺序执行，可缺省任意阶段，未用位置填零 */
} combat_rule;
typedef struct combat_hit_input {
    uint32_t mode, external_hit; /* external_hit 必须为 0 或 1 */
    float distance_m, angle_deg; /* GEOMETRY：非负距离、绝对夹角 0..180 度 */
    float hit_roll; /* 调用者提供的均匀随机采样 [0,1) */
} combat_hit_input;
typedef struct combat_damage_input {
    float attack, critical_roll;
} combat_damage_input;
typedef struct combat_defense_input {
    float defense, resistance; /* resistance 为 0..1 的减伤比例 */
    float block_rate, block_damage_multiplier, block_roll; /* 格挡剩余伤害倍率 0..1 */
} combat_defense_input;
typedef struct combat_damage_result {
    float raw_damage;
    uint32_t critical;
} combat_damage_result;
typedef struct combat_defense_result {
    float final_damage, damage_reduction;
    uint32_t blocked;
} combat_defense_result;
typedef struct combat_attack_input {
    combat_hit_input hit;
    combat_damage_input damage;
    combat_defense_input defense;
} combat_attack_input;
typedef struct combat_attack_result {
    combat_error error; /* 批量计算的单行状态 */
    uint32_t hit, critical, blocked;
    float raw_damage, damage_reduction, final_damage;
} combat_attack_result;

/* 计算接口不分配内存，不持有角色，不读取时钟或内部随机数。 */
combat_error combat_calculate_hit(const combat_rule* rule,const combat_hit_input* input,uint32_t* out_hit);
combat_error combat_calculate_damage(const combat_rule* rule,const combat_damage_input* input,combat_damage_result* out);
combat_error combat_calculate_defense(const combat_rule* rule,float raw_damage,const combat_defense_input* input,combat_defense_result* out);
combat_error combat_resolve_attack(const combat_rule* rule,const combat_attack_input* input,combat_attack_result* out);
/* 同一规则、独立输入；输出保持顺序。顶层错误不写出；无效输入见各行 error。 */
combat_error combat_resolve_attacks(const combat_rule* rule,const combat_attack_input* inputs,uint32_t count,combat_attack_result* out);
uint32_t combat_get_attack_input_stride(void);
uint32_t combat_get_attack_result_stride(void);
#ifdef __cplusplus
}
#endif
#endif
