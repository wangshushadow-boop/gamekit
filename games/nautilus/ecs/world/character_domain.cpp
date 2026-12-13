#include "nautilus/rules/config_document.hpp"
#include "nautilus/rules/character_config.hpp"
#include "nautilus/ecs/world/character_domain.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "gamekit/character/template_loader.hpp"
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
CharacterDomain::CharacterDomain(const std::filesystem::path& root,Config profile,ItemIds ids)
    :profile_(std::move(profile)),inventory_(characters_,profile_,std::move(ids)){
    for(const auto* kind:{"player","rabbit","beast"}){
        auto definition=load_character_template(root,kind);
        if(!definition||!valid_role(definition.value)||characters_.register_template(std::move(definition.value))!=ch::CharacterError::none)
            throw std::runtime_error("角色模板无效");
    }
    inventory_.load_templates(root);
    economy_.load_catalog(root);
}
bool CharacterDomain::create(uint64_t id,EntityId entity,const CharacterData* saved,bool starter){
    if(!id||records_.contains(id))return false;
    CharacterState handle;handle.id=id;handle.actor=entity;
    if(saved&&(!std::isfinite(saved->hp)||saved->hp<=0||
               !handle.collection.restore({saved->collection_mask,collection_entries})||
               (saved->stamina&&(!std::isfinite(*saved->stamina)||*saved->stamina<0))))return false;
    if(characters_.create(entity,"nautilus_player")!=ch::CharacterError::none)return false;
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
        }else if(inventory_.give(handle.actor,"nautilus_tool")!=inv::InventoryError::none||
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
bool CharacterDomain::grant_starter_items(uint64_t id){
    auto* state=find(id);
    return state&&inventory_.grant_starter_items(state->actor);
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
    try{execute();}
    catch(...){inventory_.set_mutation_sink({});throw;}
    inventory_.set_mutation_sink({});
    return changes;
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
       characters_.create(actor,"nautilus_player",old.value.faction)!=ch::CharacterError::none)throw std::logic_error("重建角色失败");
    inventory_.restore_after_respawn(actor,recovery);
}
CharacterData CharacterDomain::capture(uint64_t id)const{
    const auto& handle=records_.at(id);
    const auto stats=characters_.get_snapshot(handle.actor);
    if(!stats)throw std::logic_error("角色不存在");
    CharacterData data;data.entity_id=handle.actor;
    data.gold=economy_.balance(handle.wallet);
    data.hp=stats.value.resources.at("health");data.stamina=stats.value.resources.at("stamina");
    data.collection_mask=static_cast<uint32_t>(handle.collection.capture().found);data.quickslots=handle.quickslots;
    inventory_.capture(handle.actor,data);
    return data;
}
void CharacterDomain::apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only){
    if(change.category=="progression"){
        for(const auto* kind:{"player","rabbit","beast"}){
            if(!change.changed(std::string("progression.character.")+kind))continue;
            auto candidate=load_character_template(root,kind);
            if(!candidate||!valid_role(candidate.value)||candidate.value.id!="nautilus_"+std::string(kind)||
               (validate_only?characters_.validate_config(candidate.value):characters_.apply_config(std::move(candidate.value)))!=ch::CharacterError::none)
                throw std::runtime_error("角色模板无效");
        }
    }else if(change.category=="items"){
        inventory_.apply_template(root,next,CombatGeometry::load(root),validate_only);
    }else if(change.changed("trade.economy.shop")){
        economy_.apply_prices(root,validate_only);
    }
    if(!validate_only){
        profile_.bag_slots=next.bag_slots;
        profile_.bag_weight_g=next.bag_weight_g;
        profile_.items=next.items;
        profile_.shop_reach=next.shop_reach;
    }
}
}
