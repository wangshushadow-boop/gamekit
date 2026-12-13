#include "nautilus/surface/motion_state.hpp"
#include "nautilus/ecs/systems/actor_lifecycle_system.hpp"
#include "nautilus/ecs/systems/npc_system.hpp"
#include "nautilus/business/simulation/characters.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include <yaml-cpp/yaml.h>
#include "nautilus/ecs/world/character_domain.hpp"
#include "nautilus/ecs/world/actor_changes.hpp"
#include "gamekit/spawn/spawn.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>
namespace nautilus {
namespace ch=gamekit::character;
namespace spawn=gamekit::spawn;
namespace life=business::simulation::characters;
namespace npc=business::civilization::npc;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
void apply_order(const ActorRuntime& actor,ch::CharacterManager& characters){
    const auto& order=actor.spawn.order;
    if(!order||order->duty!=npc::Duty::reinforcement)return;
    require(characters.set_level(actor.id,order->level)==ch::CharacterError::none&&
        characters.set_modifier(actor.id,{"reinforcement","attack",ch::ModifierOperation::add,float(order->strength)})==
            ch::CharacterError::none,"出警数值无效");
}
void equip_actor(ActorRuntime& actor,InventorySystem& inventory,const YAML::Node& row){
    const auto id=actor.id;
    actor.ensure_input();actor.ensure_ability();
    if(actor.spawn.order&&actor.spawn.order->duty==npc::Duty::reinforcement){
        const auto gear=inventory.gear_index("nautilus_sword");
        require(gear>=0&&inventory.equip_npc(id,static_cast<uint32_t>(gear+1)),"出警装备无效");
    }
    if(row["gear"])for(const auto& item:row["gear"]){
        const auto gear=inventory.gear_index(item.as<std::string>());
        require(gear>=0&&inventory.equip_npc(id,static_cast<uint32_t>(gear+1)),"出生装备无效");
    }
    if(row["spares"])for(const auto& item:row["spares"]){
        const auto gear=inventory.gear_index(item.as<std::string>());
        require(gear>=0&&(inventory.gear_slot(gear)==NAUTILUS_SLOT_MAIN_HAND||
            inventory.gear_slot(gear)==NAUTILUS_SLOT_OFF_HAND),"备用装备无效");
        const auto item_id=inventory.grant_npc_item(id,static_cast<uint32_t>(gear+1));
        require(item_id!=0,"备用装备容量不足");actor.ai.weapon_items.push_back(item_id);
    }
    for(uint32_t hand:{NAUTILUS_SLOT_MAIN_HAND,NAUTILUS_SLOT_OFF_HAND}){
        const auto held=inventory.worn_item_for(id,hand);
        if(held)actor.ai.weapon_items.push_back(held);
    }
}
void restore_actor(ActorRuntime& actor,ch::CharacterManager& characters,const SpawnIdentity& saved){
    const auto id=actor.id;
    const auto stats=value(characters.get_snapshot(id));
    auto restore=[&](const char* key,double amount){
        const auto full=stats.resources.at(key);
        require(amount>=0&&amount<=full&&bool(characters.apply_resource_delta(id,key,float(amount-full))),"生成角色资源无效");
    };
    restore("stamina",saved.stamina);restore("health",saved.hp);
    require(std::isfinite(saved.rest)&&saved.rest>=0&&(saved.hp==0)==(saved.rest>0),"重生倒计时无效");
    if(saved.rest)actor.set_mode(NAUTILUS_REST,saved.rest);
}
}
void ActorLifecycleSystem::append_actor(ActorRuntime actor){
    const auto slot=actors_.size();
    const auto id=actor.id;
    const bool tactical=actor.profile.behavior.algorithm==AIBehavior::tactical;
    ActorChanges changes(actors_);
    changes.create(std::move(actor),{.input=tactical,.ability=tactical});
    require(changes.flush(),"实体注册失败");
    try{spatial_system_.register_actor(actors_[slot],slot);}
    catch(...){
        spatial_system_.remove_actor(id);
        require(actors_.erase(id),"实体注册回滚失败");
        throw;
    }
}
EntityId ActorLifecycleSystem::spawn_at(const ActorProfile& profile,Pose pose,GroupRules rules,
        std::shared_ptr<const npc::Order> order){
    if(profile.role==EntityKind::character||!valid_pose(pose))return 0;
    SceneEntities::Reservation reservation(world_.entities(),profile.role);
    const auto id=reservation.id();
    ActorRuntime actor(id,{ControllerKind::ai});
    actor.profile=profile;
    actor.spawn.order=std::move(order);
    actor.pose=actor.spawn.nest=pose;
    sync_surface_motion(actor);
    if(!actor.action.state.configure(rules)||characters_.create(id,profile.definition_id)!=ch::CharacterError::none)return 0;
    try{
        apply_order(actor,characters_);
        if(profile.behavior.algorithm==AIBehavior::tactical)equip_actor(actor,inventory_system_,YAML::Node{});
        append_actor(std::move(actor));
    }catch(...){
        inventory_system_.release_actor(id);
        characters_.destroy(id);
        throw;
    }
    reservation.commit();
    return id;
}
void ActorLifecycleSystem::spawn_actors(const std::string& yaml){
    const auto rows=YAML::Load(yaml);
    require(domain_&&rows.IsSequence(),"出生配置必须是列表");
    uint32_t total=0;
    std::set<std::pair<npc::Duty,uint64_t>> assigned;
    // 单独的随机流只用于生态分布，保持同一种子的结果可复现。
    std::mt19937 rng(planet_.seed()^0x739a5d21u);
    auto random=[&](){return double(rng())/4294967296.;};
    for(const auto& row:rows){
        require(row.IsMap()&&row["definition_id"].IsScalar(),"出生条目缺少角色定义");
        const auto& profile=domain_->profile(row["definition_id"].as<std::string>());
        require(profile.role!=EntityKind::character,"不能通过出生列表生成玩家");
        const bool scattered=row["count"].IsDefined();
        const auto count=scattered?row["count"].as<uint32_t>():1u;
        require(count&&spawn::fits_capacity(total,count,max_surface_spawns),"出生数量超限");
        total+=count;
        size_t fields=scattered?2:3;
        std::shared_ptr<const npc::Order> order;
        if(row["order"]){
            order=std::make_shared<npc::Order>(npc::Order::restore(row["order"]));
            require(scattered&&row.size()==3&&order->count==count&&profile.definition_id==order->definition()&&
                (order->duty!=npc::Duty::work||NpcSystem::workplace(*order))&&
                assigned.emplace(order->duty,order->id).second,"NPC 指令与出生组不匹配");
            ++fields;
        }
        for(auto key:{"faction","gear","spares","companion"})if(row[key])++fields;
        require(row.size()==fields&&(!row["gear"]||row["gear"].IsSequence())&&
            (!row["spares"]||row["spares"].IsSequence()),"出生条目字段无效");
        const auto x=scattered?0.:row["x_m"].as<double>(),z=scattered?0.:row["z_m"].as<double>();
        const auto faction=row["faction"]?row["faction"].as<std::string>():std::string{};
        const bool companion=row["companion"]&&row["companion"].as<bool>();
        const bool tactical=profile.behavior.algorithm==AIBehavior::tactical;
        require(!companion||profile.behavior.algorithm==AIBehavior::forage,"可喂食伙伴必须具备觅食行为");
        require(tactical||(!row["gear"]&&!row["spares"]),"只有战术行为支持穿戴和切换装备");
        require(std::isfinite(x)&&std::isfinite(z)&&std::hypot(x,z)<config_.radius*2&&
                (!row["faction"]||combat_factions().contains(faction)),"出生位置或阵营无效");
        for(uint32_t instance=0;instance<count;++instance){
            const auto& entities=world_.entities();
            const auto* saved=entities.restored_actor(profile.role,profile.definition_id);
            require(!order||saved,"NPC 指令缺少实体");
            Pose pose;
            if(saved){
                require(valid_pose(saved->pose)&&valid_pose(saved->nest)&&combat_factions().contains(saved->faction),"生成角色存档无效");
                pose=saved->nest;
            }else if(!scattered){
                pose=place(x,z,config_.radius);
                const double range=std::hypot(x,z);
                // 出生区外围遇水或障碍时沿等距圆向两侧寻找空地。
                if(range>12&&!safe_spawn(pose.p)){
                    const auto alternate=spawn::find_point({360},[&](spawn::Attempt attempt)->std::optional<Pose>{
                        const int i=static_cast<int>(attempt.index)+1;
                        const double angle=std::atan2(z,x)+(i%2?1:-1)*((i+1)/2)*std::numbers::pi/180;
                        const auto candidate=place(range*std::cos(angle),range*std::sin(angle),config_.radius);
                        if(!safe_spawn(candidate.p))return std::nullopt;
                        return candidate;
                    });
                    require(alternate.has_value(),"找不到可用的定点出生位置");
                    pose=*alternate;
                }
            }else{
                const auto candidate=tactical?random_combatant_pose(total-count+instance,instance<2):
                    spawn::find_point({4096,512},[&](spawn::Attempt attempt)->std::optional<Pose>{
                        const auto phi=2*std::numbers::pi*random();
                        double theta;
                        if(!instance&&attempt.preferred)theta=(12+8*random())/config_.radius;
                        else if(config_.radius>=90.&&instance<=count/2&&attempt.preferred)theta=(25+45*random())/config_.radius;
                        else theta=std::acos(2*random()-1);
                        const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
                        if(!safe_spawn(p))return std::nullopt;
                        return Pose{p,toward(p,Pose{}.p)};
                    });
                require(candidate.has_value(),"星球可用出生空间不足");
                pose=*candidate;
            }
            const auto id=saved?saved->id:entities.spawn(profile.role);
            ActorRuntime actor(id,{ControllerKind::ai});
            actor.profile=profile;
            actor.spawn.companion=companion;
            actor.spawn.order=order;
            actor.spawn.random_spawn=scattered&&tactical&&!order;
            actor.spawn.nest=pose;actor.pose=saved?saved->pose:pose;
            sync_surface_motion(actor);
            require(characters_.create(id,profile.definition_id,saved?saved->faction:faction)==ch::CharacterError::none,"角色数值初始化失败");
            try{
                apply_order(actor,characters_);
                if(tactical)equip_actor(actor,inventory_system_,row);
                if(saved)restore_actor(actor,characters_,*saved);
                append_actor(std::move(actor));
            }catch(...){inventory_system_.release_actor(id);characters_.destroy(id);throw;}
        }
    }
}
void ActorLifecycleSystem::capture(PlanetProgress& out)const{
    out.spawns.clear();
    for(const auto& actor:actors_){
        if(actor.character)continue;
        const auto stats=value(characters_.get_snapshot(actor.id));
        out.spawns.push_back({actor.id,actor.profile.role,stats.definition_id,stats.faction,actor.pose,actor.spawn.nest,
            stats.resources.at("health"),stats.resources.at("stamina"),actor.behavior.mode==NAUTILUS_REST?actor.behavior.remaining_s:0.});
    }
}
void ActorLifecycleSystem::respawn(ActorId id){
    const auto slot=actors_.index_of(id);
    require(slot.has_value()&&!actors_.structure_locked(),"角色不在重生提交阶段");
    const auto index=*slot;
    auto& current=actors_[index];
    const auto old_id=current.id;
    // 持久角色当前在死亡步末重生。临时实体还允许场景直接请求替换。
    if(current.character||current.behavior.mode==NAUTILUS_REST){
        const auto stats=value(characters_.get_snapshot(old_id));
        const auto state=life::life_state(stats.resources.at("health"),0.);
        require(current.behavior.mode==NAUTILUS_REST&&state&&life::can_respawn(*state,current.behavior.remaining_s),
                "角色尚未满足重生条件");
    }
    // 先构造完整新行，避免遗漏旧实例的命令、碰撞反馈、状态效果或 AI 记忆。
    const auto prepare=[&](ActorId id){
        ActorRuntime next(id,current.controller(),current.character.get());
        next.profile=current.profile;
        next.spawn=current.spawn;
        next.ai.weapon_items=current.ai.weapon_items;
        next.action.state=current.action.state;
        next.action.state.reset();
        if(current.control)next.ensure_input();
        if(current.combat)next.ensure_ability();
        // 重生搜索耗尽时沿用原出生点，首次生成则必须找到合法位置。
        if(next.spawn.random_spawn)next.spawn.nest=random_combatant_pose(static_cast<uint32_t>(id),false).value_or(next.spawn.nest);
        next.pose=next.spawn.nest;
        sync_surface_motion(next);
        return next;
    };
    if(current.character){
        require(domain_!=nullptr,"驻留角色缺少角色域");
        auto next=prepare(old_id);
        domain_->renew_body(*current.character,old_id);
        combat_executor_.retire_actor(old_id);
        require(actors_.replace(index,std::move(next)),"驻留角色重生失败");
        spatial_system_.update_actor(actors_,actors_[index]);
        return;
    }
    const auto kind=current.profile.role;
    const auto faction=value(characters_.get_snapshot(old_id)).faction;
    SceneEntities::Reservation reservation(world_.entities(),kind);
    auto next=prepare(reservation.id());
    const auto replacement=next.id;
    require(characters_.create(replacement,current.profile.definition_id,faction)==ch::CharacterError::none,"角色数值重建失败");
    InventorySystem::Recovery recovery;
    try{apply_order(next,characters_);recovery=inventory_system_.release_for_respawn(old_id);}
    catch(...){characters_.destroy(replacement);throw;}
    inventory_system_.restore_after_respawn(replacement,recovery);
    require(characters_.destroy(old_id)==ch::CharacterError::none,"destroy actor");
    combat_executor_.retire_actor(old_id);
    require(actors_.replace(index,std::move(next)),"临时实体重生失败");
    reservation.commit();
    spatial_system_.remove_actor(old_id);
    world_.entities().retire(old_id,kind);
    spatial_system_.register_actor(actors_[index],index);
}
std::optional<Pose> ActorLifecycleSystem::random_combatant_pose(uint32_t salt,bool nearby) const{
    std::mt19937 rng(planet_.seed()^0x831af3u^(salt*0x9e3779b9u));
    auto random=[&](){return double(rng())/4294967296.;};
    const double safe_distance=std::min(36.,config_.radius);
    return spawn::find_point({8192,512},[&](spawn::Attempt attempt)->std::optional<Pose>{
        // 每类前两名优先出现在步行可达的外围，其余按球面面积均匀抽样。
        const double phi=2*std::numbers::pi*random();
        const double theta=nearby&&attempt.preferred&&config_.radius>=60?
            (safe_distance+30*random())/config_.radius:std::acos(2*random()-1);
        if(theta*config_.radius<safe_distance)return std::nullopt;
        const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
        if(!safe_spawn(p)||distance(p,Pose{}.p)<safe_distance)return std::nullopt;
        for(const auto& hit:spatial_system_.cells().range_candidates(p,5,layer(Layer::actor)|layer(Layer::building))){
            if(distance(p,hit.position)<(hit.layer==Layer::actor?3.:5.))return std::nullopt;
        }
        return Pose{p,toward(p,Pose{}.p)};
    });
}
bool ActorLifecycleSystem::safe_spawn(Vec3 p) const{
    if(world_.water_at(p)||distance(p,Pose{}.p)<12)return false;
    const auto mask=layer(Layer::nest)|layer(Layer::scenery)|layer(Layer::resource)|layer(Layer::bush);
    const auto padding=config_.player_radius_m+.2;
    for(const auto& hit:spatial_system_.cells().range_candidates(p,std::max(3.,spatial_system_.obstacle_extent()+padding),mask)){
        double gap=hit.layer==Layer::nest?3.:1.;
        if(hit.layer==Layer::scenery)gap=world_.scenery()[hit.payload].radius_m+padding;
        if(hit.layer==Layer::resource)gap=resource_radius(world_.resources()[hit.payload].kind)+padding;
        if(distance(p,hit.position)<gap)return false;
    }
    return true;
}
}
