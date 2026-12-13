#ifndef NAUTILUS_API_H
#define NAUTILUS_API_H
#include <stdint.h>
#include "gamekit/common/vector.h"
#include "gamekit/spatial/types.h"
#if defined(_WIN32) && defined(nautilus_api_EXPORTS)
#define NAUTILUS_API __declspec(dllexport)
#else
#define NAUTILUS_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef struct nautilus_context nautilus_context;
typedef int32_t nautilus_error;
enum { NAUTILUS_OK=0, NAUTILUS_INVALID_ARGUMENT=1, NAUTILUS_BUFFER_TOO_SMALL=2,
       NAUTILUS_CONFIG_ERROR=3, NAUTILUS_INVALID_SAVE=4, NAUTILUS_QUEUE_FULL=5, NAUTILUS_INTERNAL_ERROR=6, NAUTILUS_DENIED=7, NAUTILUS_UNKNOWN_PLANET=8,
       NAUTILUS_OUT_OF_REACH=9, NAUTILUS_NO_MATERIALS=10, NAUTILUS_NO_SPACE=11, NAUTILUS_FACILITY_BUSY=12,
       NAUTILUS_NOT_READY=13, NAUTILUS_FULL_HEALTH=14, NAUTILUS_INVALID_PLACEMENT=15, NAUTILUS_STALE_REVISION=16 };
/* 仅用于模型与碰撞预设，身份、属性和行为由角色定义决定。 */
enum { NAUTILUS_APPEARANCE_HUMAN=0, NAUTILUS_APPEARANCE_RABBIT=1, NAUTILUS_APPEARANCE_BEAST=2 };
enum { NAUTILUS_IDLE=0, NAUTILUS_WINDUP=1, NAUTILUS_CHARGE=2, NAUTILUS_RECOVER=3, NAUTILUS_STUNNED=4, NAUTILUS_FLEE=5, NAUTILUS_REST=6, NAUTILUS_CHASE=7, NAUTILUS_RETURN=8 };
enum { NAUTILUS_WALK=0, NAUTILUS_SPRINT=1, NAUTILUS_CROUCH=2, NAUTILUS_GUARD=3, NAUTILUS_DODGE=4, NAUTILUS_STEP_DODGE=5 };
enum { NAUTILUS_INPUT_SPRINT=1, NAUTILUS_INPUT_CROUCH=2, NAUTILUS_INPUT_SECONDARY=4, NAUTILUS_INPUT_JUMP_HELD=8, NAUTILUS_INPUT_BOW_AIM=16, NAUTILUS_INPUT_PRIMARY=32 }; /* 地面跳跃蓄力；NAUTILUS_JUMP 表示释放并起跳 */
enum { NAUTILUS_ACTION_NONE=0, NAUTILUS_INTERACT=1, NAUTILUS_PLANT=2, NAUTILUS_PRIMARY_ACTION=3, NAUTILUS_JUMP=4, NAUTILUS_BUY_BERRY=5, NAUTILUS_SELL_BERRY=6, NAUTILUS_BUY_SEED=7, NAUTILUS_BUY_TOOL=8, NAUTILUS_EQUIP_TOOL=9,
       NAUTILUS_GATHER_WOOD=10, NAUTILUS_GATHER_STONE=11, NAUTILUS_REMOVE_BUILDING=16, NAUTILUS_EQUIP_BASIC_TOOL=17,
       NAUTILUS_DODGE_FORWARD=18, NAUTILUS_HEAVY_ATTACK=20, NAUTILUS_STEP_EVADE=21, NAUTILUS_ATTACK_PRESS=22, NAUTILUS_ATTACK_RELEASE=23, NAUTILUS_QUICKSLOT_1=24, NAUTILUS_QUICKSLOT_2=25, NAUTILUS_QUICKSLOT_3=26, NAUTILUS_QUICKSLOT_4=27,
       NAUTILUS_JUMP_PRESS=28, NAUTILUS_SECONDARY_ACTION=29, NAUTILUS_SECONDARY_ATTACK_PRESS=30, NAUTILUS_SECONDARY_ATTACK_RELEASE=31, NAUTILUS_SECONDARY_HEAVY_ATTACK=32 };
/* 输入通道绑定由装备配置解析，客户端只提交通道意图。 */
enum { NAUTILUS_BIND_NONE=0, NAUTILUS_BIND_ATTACK=1, NAUTILUS_BIND_GUARD=2, NAUTILUS_BIND_AIM=3 }; /* 新按下：空中触发第二跳，地面蓄力仍在松开时起跳 */
enum { NAUTILUS_WELCOME=0, NAUTILUS_FED=1, NAUTILUS_NO_FRUIT=2, NAUTILUS_BAG_FULL=3,
       NAUTILUS_COLLECTED=4, NAUTILUS_NEED_BERRY=5, NAUTILUS_TOO_CLOSE=6, NAUTILUS_PLANTED=7,
       NAUTILUS_RESPAWN=8, NAUTILUS_ANIMAL_REST=9, NAUTILUS_BLOCKED=10, NAUTILUS_HURT=11,
       NAUTILUS_RABBIT_FLEE=12, NAUTILUS_BEAST_WINDUP=13, NAUTILUS_SWING=14, NAUTILUS_MISS=15,
       NAUTILUS_GARDEN_FULL=16, NAUTILUS_SHOP_FAR=17, NAUTILUS_TRADE_DONE=18, NAUTILUS_TRADE_REJECTED=19, NAUTILUS_TOOL_OWNED=20, NAUTILUS_TOOL_EQUIPPED=21,
       NAUTILUS_RESOURCE_MISSING=22, NAUTILUS_GATHERED=23, NAUTILUS_CRAFTED=24, NAUTILUS_NEED_MATERIALS=25,
       NAUTILUS_PLACE_BLOCKED=26, NAUTILUS_PLACED=27, NAUTILUS_REMOVED=28, NAUTILUS_NO_BUILDING=29, NAUTILUS_BUILDING_LIMIT=30, NAUTILUS_OWNERSHIP_REQUIRED=31, NAUTILUS_FACILITY_OCCUPIED=32 };
typedef gamekit_vec3 nautilus_vec3;
typedef struct nautilus_actor {
    nautilus_vec3 p,f; /* 单位法向、切向朝向 */
    uint64_t id;
    float hp,max_health,attack;
    uint32_t kind,mode,attackable; /* 外观预设、动作状态、相对本地玩家的锁定资格 */
} nautilus_actor;
typedef struct nautilus_bush { nautilus_vec3 p; double ready; uint64_t id; } nautilus_bush;
typedef struct nautilus_snapshot {
    nautilus_vec3 rock,home;
    double radius,height,swing,swing_duration;
    uint64_t tick,friendship;
    uint32_t berries,stance,message,bush_count,actor_count,equipment_mask; /* 前 32 个定义的旧诊断投影；实际装备使用 get_equipped_gears */
    double dodge_phase; /* -1 非闪避；0..1 为权威根运动进度 */
} nautilus_snapshot;
typedef struct nautilus_shop_state {
    uint64_t gold,merchant_gold,berry_buy_price,berry_sell_price,seed_price,tool_price;
    uint32_t seeds,merchant_berries,merchant_seeds,tool_owned,tool_equipped,merchant_tool_stock,shop_near,reserved;
} nautilus_shop_state;
enum { NAUTILUS_WOOD=1, NAUTILUS_STONE=2, NAUTILUS_STARTER_RESOURCES=4 };
typedef struct nautilus_resource { nautilus_vec3 p; double ready; uint32_t kind,reserved; uint64_t id; } nautilus_resource;
typedef struct nautilus_building { nautilus_vec3 p,f; uint64_t id; uint32_t kind,reserved; } nautilus_building;
/* 建筑目录、库存和价格由游戏层返回。旋转角使用弧度。 */
typedef struct nautilus_build_option {
    uint32_t kind,wood,stone,owned;
    char name[64];
} nautilus_build_option;
typedef struct nautilus_home_process {
    double duration_s,heal_hp;
    uint32_t input_count,output_count;
    char input_name[64],output_name[64];
} nautilus_home_process;
enum { NAUTILUS_DEPOSIT=1, NAUTILUS_WITHDRAW=2, NAUTILUS_START_JOB=3, NAUTILUS_CLAIM_JOB=4,
       NAUTILUS_USE_PILL=7, NAUTILUS_CANCEL_JOB=8 };
enum { NAUTILUS_FACILITY_NONE=0,NAUTILUS_FACILITY_STORAGE=1,NAUTILUS_FACILITY_PRODUCTION=2 };
enum { NAUTILUS_FACILITY_IDLE=0, NAUTILUS_FACILITY_RUNNING=1, NAUTILUS_FACILITY_READY=2, NAUTILUS_FACILITY_QUEUED=3,
       NAUTILUS_FACILITY_CLAIMED=4, NAUTILUS_FACILITY_CANCELLED=5 };
enum { NAUTILUS_ASSET_PUBLIC=0, NAUTILUS_ASSET_PRIVATE=1, NAUTILUS_ASSET_SHARED=2 };
enum { NAUTILUS_ASSET_VIEW=1, NAUTILUS_ASSET_DEPOSIT=2, NAUTILUS_ASSET_WITHDRAW=4,
       NAUTILUS_ASSET_USE=8, NAUTILUS_ASSET_CLAIM=16, NAUTILUS_ASSET_REMOVE=32,
       NAUTILUS_ASSET_MANAGE=64, NAUTILUS_ASSET_PUBLIC_RIGHTS=63, NAUTILUS_ASSET_ALL=127 };
typedef struct nautilus_asset_access {
    uint64_t owner,revision,organization;
    uint32_t scope,permissions,level,max_level;
} nautilus_asset_access;
typedef struct nautilus_facility_state {
    uint64_t building_id,remaining_ms;
    uint32_t kind,phase,item_count,capacity;
    uint64_t job_id,initiator,ready_at_ms;
    uint32_t output_count,claimable,cancellable,job_count;
    uint32_t job_capacity,capability;
} nautilus_facility_state;
typedef struct nautilus_production_job {
    uint64_t job_id,initiator,started_at_ms,ready_at_ms,revision;
    uint32_t phase,output_count,claimable,cancellable;
} nautilus_production_job;
typedef struct nautilus_home_state {
    uint64_t player_id,planet_id;
    double day_fraction; /* 一天的进度，0..1 */
    uint32_t wood,stone,building_count;
} nautilus_home_state;
enum { NAUTILUS_LAND=0,NAUTILUS_WATER=1,NAUTILUS_RIVER=2,NAUTILUS_MOUNTAIN=3 };
enum { NAUTILUS_CLEAR=0,NAUTILUS_RAIN=1,NAUTILUS_SAND=2,NAUTILUS_SNOWFALL=3, NAUTILUS_FOG=4, NAUTILUS_STORM=5 };
enum { NAUTILUS_FOUND_BERRY=1,NAUTILUS_FOUND_WOOD=2,NAUTILUS_FOUND_STONE=4,NAUTILUS_FOUND_RABBIT=8,
       NAUTILUS_FOUND_BEAST=16,NAUTILUS_FOUND_WATER=32,NAUTILUS_FOUND_MOUNTAIN=64 };
enum { NAUTILUS_TERRAIN_WIDTH=129,NAUTILUS_TERRAIN_HEIGHT=65,NAUTILUS_GENERATED_RESOURCES=16 };
typedef struct nautilus_terrain_sample { float height_m; uint32_t surface; } nautilus_terrain_sample;
/* 原生 Jolt 预测场景：与权威 Game 独立，不具备任何世界或战斗写入能力。 */
typedef struct nautilus_motion_scene nautilus_motion_scene;
typedef struct nautilus_motion_obstacle { nautilus_vec3 p; double radius; uint32_t kind; uint64_t id; } nautilus_motion_obstacle; /* 地物为 0，资源和建筑为世界实体编号 */
/* 局部碰撞代理兼作可见角色事实；attackable 是相对接收者的敌对准入事实，不传其他玩家私有属性。 */
typedef struct nautilus_motion_collider {
    nautilus_vec3 base,up; double radius,height;
    uint64_t id; uint32_t kind,mode,attackable;
} nautilus_motion_collider;
enum { NAUTILUS_MOTION_CURVE_MAX=64, NAUTILUS_MOTION_CANCEL=1002 };
typedef struct nautilus_motion_state {
    nautilus_vec3 p,f;
    double height_m,vertical_speed_mps,support_offset_m;
    uint32_t air_jump_ready,air_jump_press;
    double jump_charge_s;
    uint32_t dodge_command;
    double dodge_elapsed_s,dodge_duration_s,dodge_distance_m;
    nautilus_vec3 dodge_direction;
    uint64_t dodge_serial;
} nautilus_motion_state;
/* 入队成功 != 动作准入成功。固定步处理后产生只读结果；接受包括合法缓存，待确认不伪造状态。 */
enum { NAUTILUS_ACTION_ACCEPTED=0, NAUTILUS_ACTION_REJECTED=1, NAUTILUS_ACTION_PENDING=2 };
enum { NAUTILUS_ACTION_REQUEST=0, NAUTILUS_ACTION_COMMIT=1 };
typedef struct nautilus_action_result {
    uint32_t command,decision,phase;
    uint64_t target,serial;
} nautilus_action_result;
/* 读取最近一个预测固定步的请求/提交结果。out=NULL/capacity=0 查询数量，不改变模拟。 */
NAUTILUS_API nautilus_error nautilus_motion_scene_actor_results(nautilus_motion_scene*,nautilus_action_result* out,uint32_t capacity,uint32_t* written);
/* 无 Jolt 的原生构建明确返回 NAUTILUS_DENIED，不启用第二套预测规则。 */
NAUTILUS_API uint32_t nautilus_motion_available(void);
NAUTILUS_API double nautilus_motion_step_seconds(void);
/* 局部米制坐标推进一个固定步。kind 为太空 1、室内 2、副本 3，后两者禁止纵向移动。
 * facing 为零时保留原朝向。越界时仅更新朝向。position 和 forward 为独立的输入输出，失败时均不变。 */
NAUTILUS_API nautilus_error nautilus_cartesian_step(uint32_t kind,double speed_mps,
    nautilus_vec3 movement,nautilus_vec3 facing,nautilus_vec3* position,nautilus_vec3* forward);
/* 地形按固定经纬网格传入，形状单位为米。重力和体型统一由对应版本的规则提供。场景和所有输入数据由调用者独立维护。 */
NAUTILUS_API nautilus_error nautilus_motion_scene_create(double radius,
    const nautilus_terrain_sample* terrain,uint32_t terrain_count,
    const nautilus_motion_obstacle* scenery,uint32_t scenery_count,
    const nautilus_motion_obstacle* resources,uint32_t resource_count,nautilus_motion_scene** out);
NAUTILUS_API void nautilus_motion_scene_destroy(nautilus_motion_scene*);
/* 一个历史世界样本一次提交；资源冷却 0/1 按地图固定索引排列。 */
NAUTILUS_API nautilus_error nautilus_motion_scene_world(nautilus_motion_scene*,const nautilus_motion_obstacle*,uint32_t,
    const nautilus_motion_collider*,uint32_t,const uint8_t*,uint32_t);
/* 恢复本角色动作/运动同 tick 快照，借用已同步的只读规则。 */
NAUTILUS_API nautilus_error nautilus_motion_scene_actor_aim(nautilus_motion_scene*,nautilus_vec3 camera,nautilus_vec3 direction);
NAUTILUS_API nautilus_error nautilus_motion_scene_load_rules(nautilus_motion_scene*,const char* root,uint64_t revision);
NAUTILUS_API nautilus_error nautilus_motion_scene_restore_actor(nautilus_motion_scene*,uint64_t revision,const char* snapshot);
NAUTILUS_API nautilus_error nautilus_motion_scene_actor_input(nautilus_motion_scene*,nautilus_vec3 movement,nautilus_vec3 facing,
    uint32_t flags,uint32_t command,uint64_t target,uint64_t item,uint32_t update_continuous);
NAUTILUS_API nautilus_error nautilus_capture_actor_simulation(nautilus_context*,const char** data,uint32_t* size);

typedef struct nautilus_planet_state {
    uint32_t style,seed,generator_version,resource_count,weather,collection_mask,width,height;
    uint32_t planet_type_id; /* 类型定义 ID。style 仅为客户端外观预设。 */
} nautilus_planet_state;
/* 固定场景实体：同一份球面位置用于移动碰撞和引擎表现。 */
enum { NAUTILUS_SCENERY_HOUSE=1,NAUTILUS_SCENERY_ROCK=2,NAUTILUS_SCENERY_TREE=3,
       NAUTILUS_SCENERY_TREE_ALT=4,NAUTILUS_SCENERY_PINE=5,NAUTILUS_SCENERY_DRY_TREE=6,
       NAUTILUS_SCENERY_TABLE=7,NAUTILUS_SCENERY_CHAIR=8,NAUTILUS_SCENERY_SHIP=9,
       NAUTILUS_SCENERY_HOME_WALL=10,NAUTILUS_SCENERY_YARD_FENCE=11 };
typedef struct nautilus_scenery {
    nautilus_vec3 p;
    double radius_m; /* 地表阻挡半径，树木使用树干半径 */
    uint32_t kind,reserved;
} nautilus_scenery;
/* out=NULL/capacity=0 查询数量；静态目录只需在进入星球时读取一次。 */
NAUTILUS_API nautilus_error nautilus_get_scenery(const nautilus_context*,nautilus_scenery* out,uint32_t capacity,uint32_t* written);
typedef struct nautilus_event { uint64_t tick; uint32_t message,reserved; } nautilus_event;
/* 战斗事件与 UI 消息分离：实际扣血后产生一次；位置是命中时的单位径向，方向为切向受力方向。 */
enum { NAUTILUS_IMPACT_BLOCKED=1, NAUTILUS_IMPACT_CRITICAL=2, NAUTILUS_IMPACT_KILLED=4, NAUTILUS_IMPACT_STAGGER=8, NAUTILUS_IMPACT_HEAVY=16, NAUTILUS_IMPACT_CONTACT=32, NAUTILUS_IMPACT_COUNTER=64, NAUTILUS_IMPACT_PERFECT_GUARD=128 };
typedef struct nautilus_impact {
    uint64_t event_id,tick,attacker_id,target_id;
    nautilus_vec3 p,direction;
    nautilus_vec3 contact_world; /* 实际扫掠接触点，米；CONTACT 标志存在时有效 */
    float damage; /* 实际扣除生命值，不包含超杀伤害 */
    uint32_t flags,attacker_kind,target_kind,gear; /* gear: 动态目录索引；0 表示非装备攻击 */
} nautilus_impact;
/* 有效窗口内按固定步扫掠；无引擎参考执行器仍使用单次判定。Approach 不推进动画时间。 */
enum { NAUTILUS_ATTACK_IDLE=0,NAUTILUS_ATTACK_APPROACH=1,NAUTILUS_ATTACK_WINDUP=2,NAUTILUS_ATTACK_ACTIVE=3,NAUTILUS_ATTACK_RECOVERY=4,NAUTILUS_ATTACK_PREPARE=5,NAUTILUS_ATTACK_CHARGE=6 };
/* 动作取消能力位；闪避仅在攻击进度小于配置阈值时可立即取消。 */
enum { NAUTILUS_CANCEL_DODGE=1, NAUTILUS_CANCEL_GUARD=2, NAUTILUS_CANCEL_MOVE=4, NAUTILUS_CANCEL_JUMP=8 };
enum { NAUTILUS_PLAYER_IDLE=0, NAUTILUS_PLAYER_MOVE=1, NAUTILUS_PLAYER_ATTACK=2, NAUTILUS_PLAYER_GUARD=3,
       NAUTILUS_PLAYER_DODGE=4, NAUTILUS_PLAYER_AIRBORNE=5, NAUTILUS_PLAYER_STAGGER=6 };
/* 只读战斗诊断：最近一次攻击（包括接敌）的累计计数；不改变判定结果。 */
enum { NAUTILUS_DEBUG_NONE=0,NAUTILUS_DEBUG_RUNNING=1,NAUTILUS_DEBUG_FINISHED=2,NAUTILUS_DEBUG_CANCELLED=3 };
typedef struct nautilus_combat_debug {
    uint64_t serial,target_id;
    uint32_t status,near_targets,selection_occluded,selection_angle;
    uint32_t sweep_calls,candidate_samples,geometry_contacts,range_rejected,occluded_rejected,other_rejected,applied_hits;
    double target_distance_m,attack_range_m;
} nautilus_combat_debug;
typedef struct nautilus_attack_state {
    double elapsed_s,duration_s,windup_s,active_s;
    uint32_t stage,gear,heavy,counter;
    uint64_t serial;
    uint32_t combo_step,buffered,cancel_actions,player_action;
    uint32_t dodge_buffered; /* 闪避/翻滚共用一个高优先级缓冲槽 */
    double counter_left_s,guard_age_s;
    double attack_charge_phase,attack_prepare_fraction; /* 蓄力比例、前摇已准备比例 */
    double jump_charge_phase; /* 地面跳跃蓄力进度 0..1；松开后归零 */
    nautilus_vec3 evade_direction; /* 闪避期间位移切向；非闪避为零 */
    char action_id[48],animation[48]; /* UTF-8 语义 ID；空串表示无攻击 */
    nautilus_combat_debug debug; /* 当前/最近一次攻击，空闲时仍可查看 */
    nautilus_combat_debug last_debug; /* 最近完成或取消的攻击，连击切换后仍保留 */
} nautilus_attack_state;
/* 采样请求由 C++ 决定动画相位与世界原点。提供者只返回挂点的仿射变换。
 * 禁止回调业务 API；0 成功，非零失败。类型 0 主手刃、1 副手盾、2 持弓挂点。 */
typedef struct nautilus_pose_sample_request {
    uint64_t actor_id,serial;
    nautilus_vec3 origin,forward;
    double phase;
    uint32_t kind,gear,socket,reserved;
    char animation[48];
    nautilus_vec3 action_direction; /* 世界单位方向，零表示原动画 */
} nautilus_pose_sample_request;
typedef struct nautilus_socket_frame {nautilus_vec3 origin,x,y,z;} nautilus_socket_frame;
typedef int32_t (*nautilus_pose_sampler)(void*,const nautilus_pose_sample_request*,nautilus_socket_frame*);
/* UI 只读快照，属性来自 CharacterManager 的有效属性。 */
typedef struct nautilus_player_attributes {
    float health,max_health,stamina,max_stamina,attack,defense,movement_speed_mps;
    uint32_t reserved;
} nautilus_player_attributes;
enum {
    NAUTILUS_BAG_ITEM=-1,
    NAUTILUS_SLOT_MAIN_HAND=0, NAUTILUS_SLOT_OFF_HAND=1, NAUTILUS_SLOT_HEAD=2,
    NAUTILUS_SLOT_CHEST=3, NAUTILUS_SLOT_LEGS=4, NAUTILUS_SLOT_FEET=5,
    NAUTILUS_SLOT_RING=6, NAUTILUS_SLOT_COUNT=7
};
/* 仅供内置样例与参考测试的目录初始顺序；新增定义不受枚举限制。 */
enum { NAUTILUS_GEAR_TOOL=0, NAUTILUS_GEAR_STEEL, NAUTILUS_GEAR_SWORD, NAUTILUS_GEAR_AXE, NAUTILUS_GEAR_BOW,
       NAUTILUS_GEAR_SHIELD, NAUTILUS_GEAR_HELMET, NAUTILUS_GEAR_CHEST, NAUTILUS_GEAR_LEGGINGS, NAUTILUS_GEAR_BOOTS,
       NAUTILUS_GEAR_RING, NAUTILUS_GEAR_LEATHER_VEST, NAUTILUS_GEAR_COUNT };
typedef struct nautilus_player_item {
    uint64_t id; /* 真实物品实例 ID；装备不重复计入背包 */
    uint32_t quantity;
    int32_t slot; /* 负数表示背包，非负数为装备槽 */
    char definition_id[64],name[64],category[32]; /* UTF-8，NUL 结尾 */
    int32_t target_slot; /* 可装备的目标槽，-1 表示不可穿戴 */
    int32_t bag_index; /* -1 为已装备；其余为玩家背包编号 */
    uint32_t slot_index,reserved; /* 背包内固定格号 */
} nautilus_player_item;
enum { NAUTILUS_BAG_NAME_BYTES=64 };
typedef struct nautilus_player_inventory_state {
    uint64_t gold,bag_weight_g,bag_max_weight_g;
    uint32_t bag_slots,bag_count,bag_used,item_count; /* 每包格数、背包数、总占用、快照行数 */
} nautilus_player_inventory_state;
NAUTILUS_API nautilus_error nautilus_get_player_attributes(const nautilus_context*,nautilus_player_attributes*);
typedef struct nautilus_bag_name { char text[NAUTILUS_BAG_NAME_BYTES]; } nautilus_bag_name;
NAUTILUS_API nautilus_error nautilus_get_bag_names(const nautilus_context*,nautilus_bag_name*,uint32_t capacity);
/* out=NULL/capacity=0 只查询头部；之后按 item_count 分配，调用方串行读取。 */
/* 只读背包版本号：同一活动 Game 内有效；旅行/读档后客户端须重置缓存。 */
NAUTILUS_API nautilus_error nautilus_get_inventory_revision(const nautilus_context*,uint64_t*);
NAUTILUS_API nautilus_error nautilus_get_player_inventory(const nautilus_context*,nautilus_player_inventory_state*,
    nautilus_player_item* out,uint32_t capacity);

/* 客户端注册同步空间查询；NULL 恢复原生参考实现。注册不写入存档。 */
NAUTILUS_API nautilus_error nautilus_set_spatial_query(nautilus_context*,gamekit_segment_query provider,void* user);
/* 注册引擎运动执行器；两回调必须同时非空或同时为 NULL（无引擎参考执行器）。
 * 注册跨旅行及读档有效，不序列化。实际位姿以执行器返回值为准。 */
NAUTILUS_API nautilus_error nautilus_enable_planet_physics(nautilus_context*);
NAUTILUS_API nautilus_error nautilus_set_motion_provider(nautilus_context*,gamekit_surface_motion,gamekit_vertical_motion,void* user);
/* 实例 ID 来自背包快照；装备可来自任意玩家背包。 */
/* target_slot 为用户拖放的目标槽；-1 为按定义自动选择（非 UI 命令）。 */
enum { NAUTILUS_QUICKSLOT_COUNT=4 };
/* 槽位保存装备定义编号 + 1，0 为空。phase 在换装之外为 -1。 */
/* 装备定义索引由目录动态生成；表现按 visual/geometry 语义查找，不使用位掩码。 */
typedef struct nautilus_gear_info {
    uint32_t slot,projectile,guard,gather,heavy;
    char definition_id[64],name[64],visual[64],icon[64],blade[64];
    uint32_t attack; /* 是否具备攻击能力；与格挡相互独立 */
    uint32_t attack_socket,occupies_off_hand; /* 攻击几何挂点；占用副手时仅隐藏表现与能力，不移除装备 */
} nautilus_gear_info;
/* 当前装备配置解析后的挂点局部几何。刀刃半径以世界米计。 */
typedef struct nautilus_weapon_geometry {
    nautilus_vec3 blade_a,blade_b,guard_center,guard_half,projectile_origin;
    double blade_radius_m;
    uint32_t guard_socket;
} nautilus_weapon_geometry;
typedef struct {uint64_t slots[NAUTILUS_QUICKSLOT_COUNT],held,pending;double phase;uint64_t off_hand;} nautilus_instance_quickbar; /* held/off_hand 分别为两手实例 */
/* 表现层批量读取所有具备武器控制能力的角色；控制者身份不影响布局和语义。 */
typedef struct nautilus_actor_combat_frame {
    uint64_t id;
    double height_m,dodge_phase,switch_phase,elapsed_s,duration_s,windup_s,active_s,charge,prepare,jump;
    nautilus_vec3 evade_direction;
    uint32_t stance,stage,flags,gear,gears[NAUTILUS_SLOT_COUNT],moving;
    char animation[48];
    uint64_t serial;
    double pose_phase,guard_phase; // 由同一几何配置计算；客户端不重算攻击相位
    nautilus_vec3 world_origin; // 权威根节点世界位置（含地形和高度）
    uint32_t guard_gear,reserved; // 当前可用防御装备定义，0 表示无能力
    uint32_t primary_gear,primary_binding,secondary_gear,secondary_binding; // 两个输入通道的权威来源及能力类型
    char guard_animation[48],aim_animation[48],switch_animation[48]; // 配置决定表现；蓄力动画使用 animation 字段
    nautilus_vec3 action_direction; /* 世界单位方向，零表示原动画 */
    uint32_t combo_step,buffered,heavy; /* 连段序号、后续攻击已缓冲、重击标志，均取动作系统当前值 */
} nautilus_actor_combat_frame;
NAUTILUS_API nautilus_error nautilus_motion_scene_actor_frame(nautilus_motion_scene*,nautilus_motion_state*,nautilus_actor_combat_frame*);
NAUTILUS_API nautilus_error nautilus_motion_scene_actor_step(nautilus_motion_scene*,
    nautilus_motion_state*,nautilus_actor_combat_frame*);
typedef struct nautilus_hurt_body {
    uint64_t id;
    nautilus_vec3 a,b;
    double radius,alert_range_m,view_angle_deg;
    uint64_t target_id,last_enemy;
    const char *ai_state,*disengage_reason; /* 静态 UTF-8 文本，非敌人 ai_state 为空串 */
} nautilus_hurt_body;
NAUTILUS_API nautilus_error nautilus_get_hurt_bodies(const nautilus_context*,nautilus_hurt_body*,uint32_t capacity);
NAUTILUS_API nautilus_error nautilus_get_combat_actors(const nautilus_context*,nautilus_actor_combat_frame*,uint32_t capacity,uint32_t* written);
NAUTILUS_API uint32_t nautilus_gear_count(const nautilus_context*);
NAUTILUS_API nautilus_error nautilus_get_gear_info(const nautilus_context*,uint32_t gear,nautilus_gear_info*);
NAUTILUS_API nautilus_error nautilus_get_weapon_geometry(const nautilus_context*,uint32_t gear,nautilus_weapon_geometry*);
NAUTILUS_API nautilus_error nautilus_get_equipped_gears(const nautilus_context*,uint32_t* out,uint32_t capacity);
NAUTILUS_API nautilus_error nautilus_bind_quickslot_item(nautilus_context*,uint32_t slot,uint64_t item);
NAUTILUS_API nautilus_error nautilus_get_instance_quickbar(const nautilus_context*,nautilus_instance_quickbar*);
typedef struct { uint32_t slots[NAUTILUS_QUICKSLOT_COUNT], held, pending; double phase; } nautilus_quickbar;
NAUTILUS_API nautilus_error nautilus_bind_quickslot(nautilus_context*,uint32_t slot,uint32_t gear);
NAUTILUS_API nautilus_error nautilus_swap_quickslots(nautilus_context*,uint32_t first,uint32_t second);
NAUTILUS_API nautilus_error nautilus_get_quickbar(const nautilus_context*,nautilus_quickbar*);
NAUTILUS_API nautilus_error nautilus_equip_item(nautilus_context*,uint64_t item_id,int32_t target_slot);
/* bag=-1 自动选择，cell=UINT32_MAX 自动选择空格。 */
NAUTILUS_API nautilus_error nautilus_unequip_slot(nautilus_context*,uint32_t slot,int32_t bag,uint32_t cell);
NAUTILUS_API nautilus_error nautilus_move_item(nautilus_context*,uint64_t item_id,uint32_t bag,uint32_t cell);
NAUTILUS_API nautilus_error nautilus_rename_bag(nautilus_context*,uint32_t bag,const char* name);
NAUTILUS_API void nautilus_destroy(nautilus_context* context);
/* 连续输入 walk/steer ∈ {-1,0,1}，单次动作按提交顺序排队。 */
NAUTILUS_API nautilus_error nautilus_submit_input(nautilus_context* context,int32_t walk,int32_t steer,uint32_t flags,uint32_t action);
/* 球面切向输入：movement 和 facing 为单位向量或零；零分别表示静止和保持朝向。 */
/* locked_id 为本次主手动作的手动锁定角色 ID，传 0 使用自由攻击。 */
NAUTILUS_API nautilus_error nautilus_submit_motion(nautilus_context* context,nautilus_vec3 movement,nautilus_vec3 facing,uint32_t flags,uint32_t action,uint64_t locked_id);
/* 外部提供实际经过毫秒；内部 20ms 固定步，最多补算 10 步。 */
/* P5 只读性能诊断；不改变既有结构布局。耗时为最近一次 update 的累计毫秒。 */
typedef struct nautilus_performance_state {
    double input_ms,backlog_ms,dropped_ms;
    double phase_ms[6]; /* action, movement, combat, npc, world, spatial */
    uint64_t spatial_queries,spatial_candidates,spatial_full_candidates,ai_decisions,ai_perceptions,obstacle_rebuilds;
    uint32_t steps;
} nautilus_performance_state;
/* P6 独立诊断与表现配置；不修改原有快照或性能结构布局。 */
typedef struct nautilus_lod_state {
    uint32_t counts[3]; /* 活动星球 NPC 的 LOD0/1/2 数量，不含玩家 */
    uint32_t animation_enabled,animation_near_hz,animation_far_hz;
    uint64_t far_updates,far_deferred;
    double animation_near_m,animation_far_m,animation_hysteresis_m,animation_budget_ms;
} nautilus_lod_state;
NAUTILUS_API nautilus_error nautilus_set_focus_actor(nautilus_context*,uint64_t actor_id);
NAUTILUS_API nautilus_error nautilus_get_lod(const nautilus_context*,nautilus_lod_state*);
NAUTILUS_API nautilus_error nautilus_set_profiling(nautilus_context*,uint32_t enabled);
NAUTILUS_API nautilus_error nautilus_get_performance(const nautilus_context*,nautilus_performance_state*);
NAUTILUS_API nautilus_error nautilus_update(nautilus_context* context,double elapsed_ms,uint32_t* steps);
/* 按规则或定义文件提交 UTF-8 YAML。节点键可用 definitions.集合名[稳定 ID].字段。仅校验时不发布。 */
NAUTILUS_API const char* nautilus_tuning_error(const nautilus_context*);
NAUTILUS_API nautilus_error nautilus_apply_rules(nautilus_context*,const char* staged_root,const char* path,uint32_t validate_only);
NAUTILUS_API nautilus_error nautilus_apply_section(nautilus_context* context,const char* key,const char* yaml,uint32_t validate_only);
NAUTILUS_API nautilus_error nautilus_pause(nautilus_context* context);
NAUTILUS_API nautilus_error nautilus_get_snapshot(const nautilus_context* context,nautilus_snapshot* out);
NAUTILUS_API nautilus_error nautilus_get_actors(const nautilus_context*,nautilus_actor*,uint32_t capacity);
/* 调用方先读 snapshot.bush_count，再提供足够的缓冲区；调用必须串行。 */
NAUTILUS_API nautilus_error nautilus_get_bushes(const nautilus_context* context,nautilus_bush* out,uint32_t capacity);
NAUTILUS_API nautilus_error nautilus_read_events(nautilus_context* context,nautilus_event* out,uint32_t capacity,uint32_t* written);
/* 一次性顺序消费；固定容量，传入 0 不消费。事件不写入存档。 */
NAUTILUS_API nautilus_error nautilus_read_impacts(nautilus_context*,nautilus_impact* out,uint32_t capacity,uint32_t* written);
/* 飞行箭使用星球中心为原点的米制坐标。瞄准射线按固定步输入，用于瞄准姿势与释放。 */
typedef struct nautilus_arrow { uint64_t id; nautilus_vec3 p,direction; } nautilus_arrow;
NAUTILUS_API nautilus_error nautilus_set_aim_ray(nautilus_context*,nautilus_vec3 camera,nautilus_vec3 direction);
NAUTILUS_API nautilus_error nautilus_get_arrows(const nautilus_context*,nautilus_arrow* out,uint32_t capacity,uint32_t* written);
NAUTILUS_API nautilus_error nautilus_get_attack_state(const nautilus_context*,nautilus_attack_state* out);
NAUTILUS_API nautilus_error nautilus_set_pose_sampler(nautilus_context*,nautilus_pose_sampler,void* user);
NAUTILUS_API nautilus_error nautilus_get_shop(const nautilus_context* context,nautilus_shop_state* out);
NAUTILUS_API nautilus_error nautilus_get_home(const nautilus_context*,nautilus_home_state* out);
NAUTILUS_API nautilus_error nautilus_get_buildings(const nautilus_context*,nautilus_building* out,uint32_t capacity);
/* 当前主手为目录指定的建造工具时，主操作可打开建造菜单。 */
NAUTILUS_API uint32_t nautilus_is_construction_tool_equipped(const nautilus_context*);
NAUTILUS_API nautilus_error nautilus_get_build_kinds(const nautilus_context*,uint32_t* out,uint32_t capacity,uint32_t* written);
NAUTILUS_API nautilus_error nautilus_get_build_option(const nautilus_context*,uint32_t kind,nautilus_build_option*);
NAUTILUS_API nautilus_error nautilus_get_home_process(const nautilus_context*,uint32_t kind,nautilus_home_process*);
NAUTILUS_API nautilus_error nautilus_preview_building(const nautilus_context*,uint32_t kind,double rotation_rad,
    nautilus_building* out,uint32_t* allowed);
NAUTILUS_API nautilus_error nautilus_craft_building(nautilus_context*,uint32_t kind);
NAUTILUS_API nautilus_error nautilus_place_building(nautilus_context*,uint32_t kind,double rotation_rad,uint32_t scope);
NAUTILUS_API nautilus_error nautilus_remove_building(nautilus_context*,uint64_t building_id);
/* 读取 id=0 时查询最近设施；修改必须指定当前星球上可交互的设施实例。 */
NAUTILUS_API nautilus_error nautilus_upgrade_building(nautilus_context*,uint64_t id,uint64_t expected_revision);
NAUTILUS_API nautilus_error nautilus_get_production_jobs(const nautilus_context*,uint64_t id,nautilus_production_job* out,uint32_t capacity,uint32_t* written);
NAUTILUS_API nautilus_error nautilus_get_building_access(const nautilus_context*,uint64_t building_id,nautilus_asset_access*);
NAUTILUS_API nautilus_error nautilus_set_building_access(nautilus_context*,uint64_t building_id,uint32_t scope,uint64_t expected_revision);
NAUTILUS_API nautilus_error nautilus_grant_building_access(nautilus_context*,uint64_t building_id,uint64_t member,uint32_t rights,uint64_t expected_revision);
NAUTILUS_API nautilus_error nautilus_get_facility(const nautilus_context*,uint64_t building_id,nautilus_facility_state*);
NAUTILUS_API nautilus_error nautilus_get_warehouse_items(const nautilus_context*,uint64_t building_id,
    nautilus_player_item* out,uint32_t capacity,uint32_t* written);
/* 存取指定实例和数量；服丹使用 building_id=0；其他操作忽略 item_id 和 quantity。 */
NAUTILUS_API nautilus_error nautilus_facility_action(nautilus_context*,uint64_t building_id,uint32_t operation,
    uint64_t item_id,uint32_t quantity);
NAUTILUS_API nautilus_error nautilus_get_planet(const nautilus_context*,nautilus_planet_state*);
NAUTILUS_API nautilus_error nautilus_get_terrain(const nautilus_context*,nautilus_terrain_sample*,uint32_t capacity);
NAUTILUS_API nautilus_error nautilus_get_resources(const nautilus_context*,nautilus_resource*,uint32_t capacity);
enum { NAUTILUS_UNCLAIMED=0, NAUTILUS_PRIVATE=1, NAUTILUS_ABANDONED=2, NAUTILUS_PUBLIC=3 };
enum { NAUTILUS_VISIT=0, NAUTILUS_RELOCATE=1, NAUTILUS_ABANDON=2 };
typedef struct nautilus_planet_record {
    uint64_t planet_id,owner_id; /* owner_id=0 表示无主或系统公共星球 */
    int64_t x,y,z; /* 整数宇宙距离单位 */
    uint32_t style,seed,status,planet_type_id;
} nautilus_planet_record;
typedef struct nautilus_universe_state {
    uint64_t player_id,home_planet_id,current_planet_id,tick;
    uint32_t planet_count,reserved;
} nautilus_universe_state;
typedef struct nautilus_weather_state {
    double temperature_c,wind_mps,humidity,remaining_s,day_fraction;
    uint32_t type;
    float seasonal_moisture; /* 旱季至雨季，0..1 */
} nautilus_weather_state;
/* planet_type_id 传 0 选用 world.universe.home_type_id，否则必须引用有效星球类型。 */
NAUTILUS_API nautilus_error nautilus_create_universe(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t planet_type_id,uint32_t starter_kit,nautilus_context** out);
NAUTILUS_API nautilus_error nautilus_get_universe(const nautilus_context*,nautilus_universe_state*);
NAUTILUS_API nautilus_error nautilus_get_planets(const nautilus_context*,nautilus_planet_record*,uint32_t capacity);
NAUTILUS_API nautilus_error nautilus_get_weather(const nautilus_context*,uint64_t planet_id,nautilus_weather_state*);
NAUTILUS_API nautilus_error nautilus_travel(nautilus_context*,uint64_t planet_id,uint32_t action);
/* 一次生成 UTF-8 存档。只读字节由上下文持有，直到下次捕获或销毁上下文。
   size 不含 NUL，调用方不可释放。需要保留多份快照时请自行复制。 */
NAUTILUS_API nautilus_error nautilus_capture_save(nautilus_context*,const char** data,uint32_t* size);
NAUTILUS_API nautilus_error nautilus_restore_universe(nautilus_context*,const char* data,uint32_t size);
#ifdef __cplusplus
}
#endif
#endif
