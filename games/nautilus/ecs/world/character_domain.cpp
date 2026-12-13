#include "nautilus/rules/config_document.hpp"
#include "nautilus/rules/character_config.hpp"
#include "nautilus/ecs/world/character_domain.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "gamekit/character/template_loader.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace nautilus {
namespace ch=gamekit::character;
namespace inv=gamekit::inventory;
static bool valid_role(const ch::CharacterDefinition& d){
    for(const auto key:{"attack","defense","movement_speed_mps","max_health","max_stamina"})
        if(!d.attributes.contains(key))return false;
    return d.resources.contains("health")&&d.resources.at("health")==ch::ResourceRule{"max_health",true}&&
           d.resources.contains("stamina")&&d.resources.at("stamina")==ch::ResourceRule{"max_stamina",false};
}
static std::map<std::string,BehaviorProfile> load_behaviors(const std::filesystem::path& root){
    const std::map<std::string,AIBehavior> algorithms{{"tactical",AIBehavior::tactical},{"forage",AIBehavior::forage},
        {"pursuit",AIBehavior::pursuit},{"idle",AIBehavior::idle}};
    std::map<std::string,BehaviorProfile> result;
    for(const auto& row:load_section(root,"progression.behaviors")){
        const auto id=row["id"].as<std::string>(),algorithm=row["algorithm"].as<std::string>();
        if(!algorithms.contains(algorithm))throw std::invalid_argument("未知行为算法："+id);
        auto& profile=result[id];
        profile.id=id;profile.algorithm=algorithms.at(algorithm);
        auto number=[&](const char* key){
            const auto value=row[key].as<double>();
            if(!std::isfinite(value)||value<0)throw std::invalid_argument("行为数值非法："+id+"."+key);
            return value;
        };
        const bool pursuit=profile.algorithm==AIBehavior::pursuit,idle=profile.algorithm==AIBehavior::idle;
        if(row.size()!=(idle?2u:pursuit?8u:3u))throw std::invalid_argument("行为参数与算法不匹配："+id);
        if(!idle)profile.roam_radius_m=number("roam_radius_m");
        if(!pursuit)continue;
        profile.alert_range_m=number("alert_range_m");
        profile.charge_start_m=number("charge_start_m");
        profile.leash_m=number("leash_m");
        profile.min_chase_duration_s=number("min_chase_duration_s");
        profile.chase_speed_mps=number("chase_speed_mps");
        if(!profile.charge_start_m||!profile.chase_speed_mps||profile.charge_start_m>=profile.alert_range_m||
            profile.alert_range_m>=profile.leash_m)throw std::invalid_argument("追击距离或速度非法："+id);
    }
    return result;
}
ActorDefinitions load_actor_definitions(const std::filesystem::path& root){
    const auto rows=load_section(root,"progression.character");
    if(!rows.IsSequence())throw std::invalid_argument("角色定义必须为列表");
    const auto charge_speed=load_section(root,"behavior.ai.tuning.charge_speed").as<double>();
    std::map<std::string,double> abilities;
    for(const auto& row:load_section(root,"battle.ability.innate"))abilities.emplace(row["id"].as<std::string>(),row["active_s"].as<double>());
    const std::map<std::string,EntityKind> roles{{"player",EntityKind::character},{"npc",EntityKind::npc},
        {"animal",EntityKind::animal},{"monster",EntityKind::monster},{"boss",EntityKind::boss}};
    const std::map<std::string,uint32_t> appearances{{"human",NAUTILUS_APPEARANCE_HUMAN},{"rabbit",NAUTILUS_APPEARANCE_RABBIT},{"beast",NAUTILUS_APPEARANCE_BEAST}};
    const std::map<std::string,uint32_t> discoveries{{"none",0},{"rabbit",NAUTILUS_FOUND_RABBIT},{"beast",NAUTILUS_FOUND_BEAST}};
    const auto behaviors=load_behaviors(root);
    ActorDefinitions result;
    for(const auto& row:rows){
        const auto id=row["id"].as<std::string>();
        auto& entry=result[id];
        auto& p=entry.profile;
        p.definition_id=id;
        const auto role=row["role"].as<std::string>(),appearance=row["appearance"].as<std::string>(),behavior=row["behavior_id"].as<std::string>();
        if(!roles.contains(role)||!appearances.contains(appearance)||!behaviors.contains(behavior))
            throw std::invalid_argument("角色身份、外观或行为无效："+id);
        p.role=roles.at(role);p.appearance=appearances.at(appearance);p.behavior=behaviors.at(behavior);
        const auto discovery=row["discovery"].as<std::string>();
        if(!discoveries.contains(discovery))throw std::invalid_argument("角色图鉴条目无效："+id);
        p.discovery=discoveries.at(discovery);
        p.innate_ability_id=row["innate_ability_id"].as<std::string>();
        if((!p.innate_ability_id.empty()&&!abilities.contains(p.innate_ability_id))||
           (p.behavior.algorithm==AIBehavior::pursuit&&(p.innate_ability_id.empty()||
            p.behavior.charge_start_m>charge_speed*abilities.at(p.innate_ability_id))))
            throw std::invalid_argument("角色身体能力引用无效："+id);
        p.poise=row["poise"].as<double>();
        if(!std::isfinite(p.poise)||p.poise<=0)throw std::invalid_argument("角色韧性无效："+id);
        // 剥离游戏字段后交给 Character 严格校验属性、成长和资源，未知字段仍会被拒绝。
        auto stats=YAML::Clone(row);
        for(auto key:{"role","appearance","behavior_id","discovery","innate_ability_id","poise"})stats.remove(key);
        std::string error;
        auto parsed=ch::parse_template(stats,&error);
        if(!parsed||!valid_role(parsed.value)||!combat_factions().contains(parsed.value.faction))
            throw std::invalid_argument("角色数值或阵营无效："+id+" "+error);
        entry.stats=std::move(parsed.value);
    }
    const auto player=load_section(root,"progression.player_definition_id").as<std::string>();
    if(!result.contains(player)||result.at(player).profile.role!=EntityKind::character)
        throw std::invalid_argument("玩家默认定义无效："+player);
    return result;
}
CharacterDomain::CharacterDomain(const std::filesystem::path& root,Config profile,ItemIds ids)
    :profile_(std::move(profile)),inventory_(characters_,profile_,std::move(ids)){
    player_definition_id_=load_section(root,"progression.player_definition_id").as<std::string>();
    for(auto& [id,entry]:load_actor_definitions(root)){
        max_alert_range_m_=std::max(max_alert_range_m_,entry.profile.behavior.alert_range_m);
        profiles_.emplace(id,std::move(entry.profile));
        if(characters_.register_template(std::move(entry.stats))!=ch::CharacterError::none)
            throw std::runtime_error("角色模板无效："+id);
    }
    inventory_.load_templates(root);
    quests_=QuestSystem::load(root,inventory_);
    economy_.load_catalog(root,inventory_);
}
bool CharacterDomain::create(uint64_t id,EntityId entity,const CharacterData* saved,bool starter){
    if(!id||records_.contains(id))return false;
    CharacterState handle;handle.id=id;handle.actor=entity;
    if(saved&&(!std::isfinite(saved->hp)||saved->hp<=0||
               !handle.collection.restore({saved->collection_mask,collection_entries})||
               (saved->stamina&&(!std::isfinite(*saved->stamina)||*saved->stamina<0))))return false;
    handle.definition_id=saved?saved->definition_id:player_definition_id_;
    if(saved){
        if(!quests_.valid(saved->quest_rewards,inventory_))return false;
        handle.quest_rewards=saved->quest_rewards;
    }
    if(!profiles_.contains(handle.definition_id)||profile(handle.definition_id).role!=EntityKind::character||
       (saved&&!combat_factions().contains(saved->faction)))return false;
    if(characters_.create(entity,handle.definition_id,saved?saved->faction:std::string_view{})!=ch::CharacterError::none)return false;
    auto initialize=[&](){
        const auto count=saved&&!saved->bag_names.empty()?saved->bag_names.size():profile_.bag_count;
        if(!inventory_.create_actor_bags(handle.actor,count,saved?saved->bag_slots:0,saved?saved->bag_weight_g:0))return false;
        if(saved){
            if(!inventory_.restore_loadout(handle.actor,*saved,handle.quickslots))return false;
            const auto stats=characters_.get_snapshot(handle.actor);
            if(!stats||saved->hp>stats.value.effective_attributes.at("max_health")||
                !characters_.apply_resource_delta(handle.actor,"health",float(saved->hp-stats.value.resources.at("health"))))return false;
            if(saved->stamina&&(*saved->stamina>stats.value.effective_attributes.at("max_stamina")||
                !characters_.apply_resource_delta(handle.actor,"stamina",float(*saved->stamina-stats.value.resources.at("stamina")))))return false;
        }else if(inventory_.give(handle.actor,profile_.items.inventory.roles.tool)!=inv::InventoryError::none||
                 (starter&&(!inventory_.grant_starter_items(handle.actor)||!inventory_.equip_starter_main_hand(handle.actor))))return false;
        handle.wallet=economy_.create_wallet(saved?saved->gold:profile_.player_gold);
        return true;
    };
    bool ready=false;
    try{ready=initialize();if(ready)records_.emplace(id,handle);}
    catch(...){release_assets(handle);throw;}
    if(!ready){release_assets(handle);return false;}
    return true;
}
CharacterState* CharacterDomain::find(uint64_t id)noexcept{
    auto it=records_.find(id);return it==records_.end()?nullptr:&it->second;
}
const CharacterState* CharacterDomain::find(uint64_t id)const noexcept{
    auto it=records_.find(id);return it==records_.end()?nullptr:&it->second;
}
std::vector<std::string> CharacterDomain::trade_goods()const{
    std::vector<std::string> result;
    const auto add=[&](const std::string& item){
        if(tradable_stack(item)&&std::ranges::find(result,item)==result.end())result.push_back(item);
    };
    add(profile_.items.inventory.roles.berry);
    const auto& catalog=profile_.industry.construction;
    for(const auto& site:catalog.buildings)if(site.production)
        for(const auto& output:catalog.recipes.at(site.production->recipe).outputs)add(output.item);
    return result;
}
bool CharacterDomain::grant_starter_items(uint64_t id){
    auto* state=find(id);
    return state&&inventory_.grant_starter_items(state->actor);
}
bool CharacterDomain::grant_item(uint64_t id,std::string_view definition,uint32_t count){
    const auto* state=find(id);
    return state&&count&&inventory_.valid_item(definition)&&
        count<=UINT32_MAX-inventory_.owned_count(state->actor,definition)&&
        inventory_.give(state->actor,definition,count)==inv::InventoryError::none;
}
bool CharacterDomain::grant_gold(uint64_t id,uint64_t count){
    const auto* state=find(id);
    if(!state||!count)return false;
    const auto old=economy_.balance(state->wallet);
    if(count>9007199254740991ULL-old)return false;
    economy_.restore_member_gold(state->wallet,old+count);
    return true;
}
bool CharacterDomain::deliver(uint64_t seller,uint64_t buyer,business::simulation::items::Material material,
                              const gamekit::inventory::Commit& settle){
    const auto *from=find(seller),*to=find(buyer);
    return from&&to&&seller!=buyer&&inventory_.deliver(from->actor,to->actor,material,settle);
}
bool CharacterDomain::settle_gold(uint64_t id,uint64_t expected,uint64_t next){
    const auto* state=find(id);
    if(!state||next>9007199254740991ULL||economy_.balance(state->wallet)!=expected)return false;
    economy_.restore_member_gold(state->wallet,next);
    return true;
}
std::optional<business::simulation::items::InventoryView> CharacterDomain::inventory_view(uint64_t id)const{
    const auto* state=find(id);
    if(!state)return {};
    return inventory_.inventory_view(state->actor);
}
bool CharacterDomain::consume(uint64_t id,std::span<const business::simulation::items::Material> materials,
                              const gamekit::inventory::Commit& commit){
    const auto* state=find(id);
    return state&&inventory_.consume_materials(state->actor,materials,commit);
}
bool CharacterDomain::set_health(EntityId entity,double hp){
    const auto stats=characters_.get_snapshot(entity);
    if(!stats||!stats.value.alive||!std::isfinite(hp)||hp<=0||hp>stats.value.effective_attributes.at("max_health"))return false;
    const auto current=stats.value.resources.at("health");
    const float delta=static_cast<float>(hp-current);
    // 过小的目标值可能因单精度相减而变成死亡，死亡仅由战斗系统负责。
    return current+delta>0&&bool(characters_.apply_resource_delta(entity,"health",delta));
}
std::vector<AssetChange> CharacterDomain::observe(const std::function<void()>& execute){
    // 由实体编号解析资产所属角色档案。
    std::vector<AssetChange> changes;
    inventory_.set_mutation_sink([&](ActorId actor,AssetWriteScope scope,std::string_view op,std::string_view definition,uint64_t item,uint32_t count){
        for(const auto& [id,state]:records_)if(state.actor==actor){
            changes.push_back({id,scope,std::string(op)+" "+std::string(definition)+" "+std::to_string(item)+" "+std::to_string(count)});
            break;
        }
    });
    observed_=&changes;
    try{execute();}
    catch(...){observed_=nullptr;inventory_.set_mutation_sink({});throw;}
    observed_=nullptr;
    inventory_.set_mutation_sink({});
    return changes;
}
void CharacterDomain::settle_quests(){
    for(auto& [id,character]:records_){
        if(quests_.settle(character,inventory_)&&observed_)
            observed_->push_back({id,AssetWriteScope::character,"quest_pending"});
    }
}
void CharacterDomain::release_assets(CharacterState& handle){
    inventory_.release_actor(handle.actor);
    if(handle.wallet)economy_.release_wallet(handle.wallet);
    if(characters_.destroy(handle.actor)!=ch::CharacterError::none)throw std::logic_error("释放角色失败");
}
bool CharacterDomain::destroy(uint64_t id){
    const auto it=records_.find(id);
    if(it==records_.end())return false;
    release_assets(it->second);records_.erase(it);return true;
}
void CharacterDomain::renew_body(const CharacterState& character,EntityId actor){
    // 运行行必须仍指向本域中的同一角色和实体，校验后才能卸下装备。
    if(find(character.id)!=&character||character.actor!=actor)throw std::logic_error("重生角色与实体不匹配");
    const auto old=characters_.get_snapshot(actor);
    if(!old)throw std::logic_error("重生角色不存在");
    auto recovery=inventory_.release_for_respawn(actor);
    if(characters_.destroy(actor)!=ch::CharacterError::none||
       characters_.create(actor,old.value.definition_id,old.value.faction)!=ch::CharacterError::none)throw std::logic_error("重建角色失败");
    inventory_.restore_after_respawn(actor,recovery);
}
CharacterData CharacterDomain::capture(uint64_t id)const{
    const auto& handle=records_.at(id);
    const auto stats=characters_.get_snapshot(handle.actor);
    if(!stats)throw std::logic_error("角色不存在");
    CharacterData data;data.entity_id=handle.actor;
    data.definition_id=stats.value.definition_id;data.faction=stats.value.faction;
    data.gold=economy_.balance(handle.wallet);
    data.hp=stats.value.resources.at("health");data.stamina=stats.value.resources.at("stamina");
    data.collection_mask=static_cast<uint32_t>(handle.collection.capture().found);data.quickslots=handle.quickslots;
    data.quest_rewards=handle.quest_rewards;
    inventory_.capture(handle.actor,data);
    return data;
}
void CharacterDomain::apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only){
    if(change.changed("progression.character")||change.changed("progression.behaviors")||change.changed("progression.player_definition_id")){
        auto candidates=load_actor_definitions(root);
        for(const auto& [id,old]:profiles_){
            // 已有实例的行为状态与能力授予不可在刷新过程中失效。
            if(!candidates.contains(id))throw std::invalid_argument("不可在线移除角色定义："+id);
            const auto& p=candidates.at(id).profile;
            if(old.role!=p.role||old.appearance!=p.appearance||old.behavior.algorithm!=p.behavior.algorithm||old.innate_ability_id!=p.innate_ability_id)
                throw std::invalid_argument("角色身份、外观、行为或能力变化需重启会话："+id);
        }
        double max_alert=0;
        for(auto& [id,entry]:candidates){
            max_alert=std::max(max_alert,entry.profile.behavior.alert_range_m);
            if((validate_only?characters_.validate_config(entry.stats):characters_.apply_config(std::move(entry.stats)))!=ch::CharacterError::none)
                throw std::runtime_error("角色模板不兼容："+id);
            if(!validate_only)profiles_.at(id)=std::move(entry.profile);
        }
        if(!validate_only)max_alert_range_m_=max_alert;
        if(!validate_only)player_definition_id_=load_section(root,"progression.player_definition_id").as<std::string>();
    }else if(change.category=="activities"){
        auto quests=QuestSystem::load(root,inventory_);
        if(!validate_only){
            quests_=std::move(quests);
            for(auto& [id,character]:records_)character.checked_discoveries=UINT64_MAX;
        }
    }else if(change.category=="items"){
        inventory_.apply_template(root,next,CombatGeometry::load(root),validate_only);
    }else if(change.changed("trade.economy.shop")){
        economy_.apply_prices(root,inventory_,validate_only);
    }
    if(!validate_only){
        profile_.bag_slots=next.bag_slots;
        profile_.bag_weight_g=next.bag_weight_g;
        profile_.items=next.items;
        profile_.shop_reach=next.shop_reach;
    }
}
}
