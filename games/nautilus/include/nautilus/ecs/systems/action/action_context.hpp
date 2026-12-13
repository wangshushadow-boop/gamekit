#pragma once
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/ecs/world/world_query.hpp"
#include "nautilus/ecs/systems/inventory_system.hpp"
#include "nautilus/ecs/systems/weapon_system.hpp"
#include <functional>
#include <optional>
#include <set>

namespace nautilus {
// 跨域副作用端口。只传明确请求，不允许动作组件反向调用组合根。
struct ActionEffects {
    void* user;
    void (*gather)(void*,ActorId,EntityId);
    void (*world_command)(void*,const ActorCommand&);
    void (*say)(void*,uint32_t);
};
// 动作规则只读取可见角色事实和装备事实。服务器接权威资产，预测接独立值状态；
// 端口不持有 Game，不允许预测器通过引用修改服务器属性、库存或世界。
struct ActionActorFacts {
    bool alive=false;
    float stamina=0,max_stamina=0,movement_speed_mps=0;
    std::string faction;
    gamekit::ability::Resource stamina_budget()const noexcept{return {"stamina",stamina+1e-6};}
    bool can_spend_stamina(double amount) const noexcept;
};
struct ActionAccess {
    std::function<std::optional<ActionActorFacts>(ActorId)> facts;
    std::function<bool(ActorId,float)> change_stamina;
    std::function<uint32_t(ActorId,uint32_t)> worn_gear;
    std::function<uint64_t(ActorId,uint32_t)> worn_item;
    std::function<uint32_t(ActorId,uint64_t)> item_gear;
    std::function<uint32_t(uint32_t)> gear_slot;
    std::function<nautilus_error(ActorId,uint64_t,int32_t)> equip;
    // 两端均从明确的角色事实端口取得可攻击关系，不伪造其他角色阵营或属性。
    // nullopt 表示局部预测尚未获得事实；权威查询始终返回明确的真假。
    std::function<std::optional<bool>(ActorId,ActorId)> attackable;
    static ActionAccess authority(gamekit::character::CharacterManager&,InventorySystem&);
};
// 共享依赖与配置，不拥有角色状态、不保存第二份动作时间线。
struct ActionContext {
    const Config& config_;
    ActorWorld& actors_;
    ActionAccess access_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    ActionPolicies action_policies_;
    StatusRules status_rules_;
    const ActionEffects effects_;
    const ActorSpatialRules spatial_;
    ActorWorldQuery world_{};
    // 仅当前分线、本次调度可用，由宿主按参战身份和派警记录重新投影。
    std::set<std::pair<ActorId,ActorId>> opponents_{};
    // 权威端的唯一真实体力来源仍是 CharacterManager；预测仅操作自身估计值。
    bool spend_stamina(ActorRuntime& actor,double amount);
    bool pay_ability_cost(ActorRuntime& actor,const gamekit::ability::ActivationPlan& plan);
private:
    bool debit_stamina(ActorRuntime& actor,double amount);
};
}
