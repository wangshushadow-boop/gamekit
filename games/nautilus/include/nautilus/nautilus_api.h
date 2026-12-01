#ifndef NAUTILUS_API_H
#define NAUTILUS_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct nautilus_context nautilus_context;
typedef int32_t nautilus_error;
enum { NAUTILUS_OK=0, NAUTILUS_INVALID_ARGUMENT=1, NAUTILUS_BUFFER_TOO_SMALL=2,
       NAUTILUS_CONFIG_ERROR=3, NAUTILUS_INVALID_SAVE=4, NAUTILUS_QUEUE_FULL=5, NAUTILUS_INTERNAL_ERROR=6, NAUTILUS_DENIED=7, NAUTILUS_UNKNOWN_PLANET=8 };
enum { NAUTILUS_PLAYER=0, NAUTILUS_RABBIT=1, NAUTILUS_BEAST=2 };
enum { NAUTILUS_IDLE=0, NAUTILUS_WINDUP=1, NAUTILUS_CHARGE=2, NAUTILUS_RECOVER=3, NAUTILUS_STUNNED=4, NAUTILUS_FLEE=5, NAUTILUS_REST=6 };
enum { NAUTILUS_WALK=0, NAUTILUS_SPRINT=1, NAUTILUS_CROUCH=2, NAUTILUS_GUARD=3 };
enum { NAUTILUS_INPUT_SPRINT=1, NAUTILUS_INPUT_CROUCH=2, NAUTILUS_INPUT_GUARD=4 };
enum { NAUTILUS_ACTION_NONE=0, NAUTILUS_INTERACT=1, NAUTILUS_PLANT=2, NAUTILUS_ATTACK=3, NAUTILUS_JUMP=4, NAUTILUS_BUY_BERRY=5, NAUTILUS_SELL_BERRY=6, NAUTILUS_BUY_SEED=7, NAUTILUS_BUY_TOOL=8, NAUTILUS_EQUIP_TOOL=9,
       NAUTILUS_GATHER_WOOD=10, NAUTILUS_GATHER_STONE=11, NAUTILUS_CRAFT_BENCH=12, NAUTILUS_CRAFT_CABIN=13,
       NAUTILUS_PLACE_BENCH=14, NAUTILUS_PLACE_CABIN=15, NAUTILUS_REMOVE_BUILDING=16 };
enum { NAUTILUS_WELCOME=0, NAUTILUS_FED=1, NAUTILUS_NO_FRUIT=2, NAUTILUS_BAG_FULL=3,
       NAUTILUS_COLLECTED=4, NAUTILUS_NEED_BERRY=5, NAUTILUS_TOO_CLOSE=6, NAUTILUS_PLANTED=7,
       NAUTILUS_RESPAWN=8, NAUTILUS_ANIMAL_REST=9, NAUTILUS_BLOCKED=10, NAUTILUS_HURT=11,
       NAUTILUS_RABBIT_FLEE=12, NAUTILUS_BEAST_WINDUP=13, NAUTILUS_SWING=14, NAUTILUS_MISS=15,
       NAUTILUS_GARDEN_FULL=16, NAUTILUS_SHOP_FAR=17, NAUTILUS_TRADE_DONE=18, NAUTILUS_TRADE_REJECTED=19, NAUTILUS_TOOL_OWNED=20, NAUTILUS_TOOL_EQUIPPED=21,
       NAUTILUS_RESOURCE_MISSING=22, NAUTILUS_GATHERED=23, NAUTILUS_CRAFTED=24, NAUTILUS_NEED_MATERIALS=25,
       NAUTILUS_PLACE_BLOCKED=26, NAUTILUS_PLACED=27, NAUTILUS_REMOVED=28, NAUTILUS_NO_BUILDING=29, NAUTILUS_BUILDING_LIMIT=30, NAUTILUS_OWNERSHIP_REQUIRED=31 };
typedef struct nautilus_vec3 { double x,y,z; } nautilus_vec3;
typedef struct nautilus_actor {
    nautilus_vec3 p,f; /* 单位法向、切向朝向 */
    uint64_t id;
    float hp,max_health,attack;
    uint32_t kind,mode,reserved;
} nautilus_actor;
typedef struct nautilus_bush { nautilus_vec3 p; double ready; } nautilus_bush;
typedef struct nautilus_snapshot {
    nautilus_actor actors[4]; /* 玩家、兔、两只壳角兽 */
    nautilus_vec3 rock,home;
    double radius,height,swing,swing_duration;
    uint64_t tick,friendship;
    uint32_t berries,stance,message,bush_count;
} nautilus_snapshot;
typedef struct nautilus_save_header {
    nautilus_vec3 p,f;
    double hp;
    uint64_t friendship;
    uint32_t version,berries,bush_count,reserved;
} nautilus_save_header;
/* 新接口保持原 snapshot 与 v1 存档 ABI 不变。 */
typedef struct nautilus_shop_state {
    uint64_t gold,merchant_gold,berry_buy_price,berry_sell_price,seed_price,tool_price;
    uint32_t seeds,merchant_berries,merchant_seeds,tool_owned,tool_equipped,merchant_tool_stock,shop_near,reserved;
} nautilus_shop_state;
typedef struct nautilus_save_v2_header {
    nautilus_save_header base; /* version=2 */
    uint64_t gold,merchant_gold;
    uint32_t seeds,merchant_berries,merchant_seeds,tool_owned,tool_equipped,reserved;
} nautilus_save_v2_header;
enum { NAUTILUS_WOOD=1, NAUTILUS_STONE=2, NAUTILUS_BENCH=1, NAUTILUS_CABIN=2, NAUTILUS_RESOURCE_COUNT=4 };
typedef struct nautilus_resource { nautilus_vec3 p; double ready; uint32_t kind,reserved; } nautilus_resource;
typedef struct nautilus_building { nautilus_vec3 p,f; uint64_t id; uint32_t kind,reserved; } nautilus_building;
/* 新接口独立于旧快照，避免破坏既有 C ABI。 */
typedef struct nautilus_home_state {
    uint64_t player_id,planet_id;
    double day_fraction; /* 一天的进度，0..1 */
    uint32_t wood,stone,benches,cabins,building_count,bench_wood,cabin_wood,cabin_stone;
    nautilus_resource resources[NAUTILUS_RESOURCE_COUNT];
} nautilus_home_state;
typedef struct nautilus_save_v3_header {
    nautilus_save_v2_header base; /* base.base.version=3 */
    uint64_t player_id,planet_id;
    double day_fraction;
    uint32_t wood,stone,benches,cabins,building_count,reserved;
    double resource_ready[NAUTILUS_RESOURCE_COUNT];
    uint64_t next_building_id;
} nautilus_save_v3_header;
enum { NAUTILUS_LEGACY=0,NAUTILUS_FOREST=1,NAUTILUS_OCEAN=2,NAUTILUS_DESERT=3,NAUTILUS_SNOW=4 };
enum { NAUTILUS_LAND=0,NAUTILUS_WATER=1,NAUTILUS_RIVER=2,NAUTILUS_MOUNTAIN=3 };
enum { NAUTILUS_CLEAR=0,NAUTILUS_RAIN=1,NAUTILUS_SAND=2,NAUTILUS_SNOWFALL=3, NAUTILUS_FOG=4, NAUTILUS_STORM=5 };
enum { NAUTILUS_FOUND_BERRY=1,NAUTILUS_FOUND_WOOD=2,NAUTILUS_FOUND_STONE=4,NAUTILUS_FOUND_RABBIT=8,
       NAUTILUS_FOUND_BEAST=16,NAUTILUS_FOUND_WATER=32,NAUTILUS_FOUND_MOUNTAIN=64 };
enum { NAUTILUS_TERRAIN_WIDTH=129,NAUTILUS_TERRAIN_HEIGHT=65,NAUTILUS_GENERATED_RESOURCES=16 };
typedef struct nautilus_terrain_sample { float height_m; uint32_t surface; } nautilus_terrain_sample;
typedef struct nautilus_planet_state {
    uint32_t style,seed,generator_version,resource_count,weather,collection_mask,width,height;
    double weather_time_s;
} nautilus_planet_state;
typedef struct nautilus_save_v4_header {
    nautilus_save_v3_header base; /* base.base.base.version=4 */
    uint32_t style,seed,generator_version,collection_mask,resource_count,reserved;
    double weather_time_s;
    double extra_resource_ready[NAUTILUS_GENERATED_RESOURCES-NAUTILUS_RESOURCE_COUNT];
} nautilus_save_v4_header;
typedef struct nautilus_event { uint64_t tick; uint32_t message,reserved; } nautilus_event;

/* root 包含 world.yaml、templates/ 与 combat.yaml。seed 为会话随机种子。 */
nautilus_error nautilus_create(const char* root,uint32_t seed,nautilus_context** out);
void nautilus_destroy(nautilus_context* context);
/* 连续输入 walk/steer ∈ {-1,0,1}，单次动作按提交顺序排队。 */
nautilus_error nautilus_submit_input(nautilus_context* context,int32_t walk,int32_t steer,uint32_t flags,uint32_t action);
/* 外部提供实际经过毫秒；内部 20ms 固定步，最多补算 10 步。 */
nautilus_error nautilus_update(nautilus_context* context,double elapsed_ms,uint32_t* steps);
nautilus_error nautilus_pause(nautilus_context* context);
nautilus_error nautilus_get_snapshot(const nautilus_context* context,nautilus_snapshot* out);
/* 调用方先读 snapshot.bush_count，再提供足够的缓冲区；调用必须串行。 */
nautilus_error nautilus_get_bushes(const nautilus_context* context,nautilus_bush* out,uint32_t capacity);
nautilus_error nautilus_read_events(nautilus_context* context,nautilus_event* out,uint32_t capacity,uint32_t* written);
nautilus_error nautilus_save(const nautilus_context* context,nautilus_save_header* out,nautilus_bush* bushes,uint32_t capacity);
/* 验证后重建会话，失败不修改原世界。存档格式 v1，平台自行编码 JSON/文件。 */
nautilus_error nautilus_restore(nautilus_context* context,const nautilus_save_header* save,const nautilus_bush* bushes,uint32_t count);
nautilus_error nautilus_get_shop(const nautilus_context* context,nautilus_shop_state* out);
nautilus_error nautilus_save_v2(const nautilus_context*,nautilus_save_v2_header*,nautilus_bush*,uint32_t capacity);
nautilus_error nautilus_restore_v2(nautilus_context*,const nautilus_save_v2_header*,const nautilus_bush*,uint32_t count);
/* 身份由宿主分配；本地旧入口默认 player_id=planet_id=1。 */
nautilus_error nautilus_create_world(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,nautilus_context** out);
nautilus_error nautilus_get_home(const nautilus_context*,nautilus_home_state* out);
nautilus_error nautilus_get_buildings(const nautilus_context*,nautilus_building* out,uint32_t capacity);
nautilus_error nautilus_save_v3(const nautilus_context*,nautilus_save_v3_header*,nautilus_bush*,uint32_t bush_capacity,nautilus_building*,uint32_t building_capacity);
nautilus_error nautilus_restore_v3(nautilus_context*,const nautilus_save_v3_header*,const nautilus_bush*,uint32_t bush_count,const nautilus_building*,uint32_t building_count);
/* 风格与种子一旦创建便不改变；旧接口创建 LEGACY 平坦星球。 */
nautilus_error nautilus_create_planet(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,nautilus_context** out);
nautilus_error nautilus_get_planet(const nautilus_context*,nautilus_planet_state*);
nautilus_error nautilus_get_terrain(const nautilus_context*,nautilus_terrain_sample*,uint32_t capacity);
nautilus_error nautilus_get_resources(const nautilus_context*,nautilus_resource*,uint32_t capacity);
nautilus_error nautilus_save_v4(const nautilus_context*,nautilus_save_v4_header*,nautilus_bush*,uint32_t,nautilus_building*,uint32_t);
nautilus_error nautilus_restore_v4(nautilus_context*,const nautilus_save_v4_header*,const nautilus_bush*,uint32_t,const nautilus_building*,uint32_t);
/* 宇宙目录与独立天气：原有单星球接口保持 ABI 兼容。 */
enum { NAUTILUS_UNCLAIMED=0, NAUTILUS_PRIVATE=1, NAUTILUS_ABANDONED=2, NAUTILUS_PUBLIC=3 };
enum { NAUTILUS_VISIT=0, NAUTILUS_RELOCATE=1, NAUTILUS_ABANDON=2 };
typedef struct nautilus_planet_record {
    uint64_t planet_id,owner_id; /* owner_id=0 表示无主或系统公共星球 */
    int64_t x,y,z; /* 整数宇宙距离单位 */
    uint32_t style,seed,status,reserved;
} nautilus_planet_record;
typedef struct nautilus_universe_state {
    uint64_t player_id,home_planet_id,current_planet_id,tick;
    uint32_t planet_count,reserved;
} nautilus_universe_state;
typedef struct nautilus_weather_state {
    double temperature_c,wind_mps,humidity,remaining_s,day_fraction;
    uint32_t type,reserved;
} nautilus_weather_state;
/* 初始家园 Seed 与风格由玩家选定；宇宙 Seed 来自 universe.yaml。 */
nautilus_error nautilus_create_universe(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,nautilus_context** out);
nautilus_error nautilus_get_universe(const nautilus_context*,nautilus_universe_state*);
nautilus_error nautilus_get_planets(const nautilus_context*,nautilus_planet_record*,uint32_t capacity);
nautilus_error nautilus_get_weather(const nautilus_context*,uint64_t planet_id,nautilus_weather_state*);
nautilus_error nautilus_travel(nautilus_context*,uint64_t planet_id,uint32_t action);
/* UTF-8 文本存档。先以 out=NULL/capacity=0 查询字节数；不含 NUL。 */
nautilus_error nautilus_save_universe(const nautilus_context*,char* out,uint32_t capacity,uint32_t* written);
nautilus_error nautilus_restore_universe(nautilus_context*,const char* data,uint32_t size);
#ifdef __cplusplus
}
#endif
#endif
