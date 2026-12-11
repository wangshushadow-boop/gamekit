#include "nautilus/character_domain.hpp"
#include "nautilus/systems/combat_geometry.hpp"
#include "gamekit/character/template_loader.hpp"
#include <cmath>
#include <stdexcept>
namespace nautilus {
namespace ch=gamekit::character;
namespace inv=gamekit::inventory;
CharacterDomain::CharacterDomain(const std::filesystem::path& root,const std::string& generation)
    :profile_(load_config(root/"world.yaml",generation)){
    for(const auto* kind:{"player","rabbit","beast"}){
        auto definition=ch::load_template(root/"templates/character"/(std::string(kind)+".yaml"));
        if(!definition||characters_.register_template(std::move(definition.value))!=ch::CharacterError::none)
            throw std::runtime_error("角色模板无效");
    }
    inventory_.load_templates(root);
    economy_.load_catalog(root);
}
bool CharacterDomain::create(uint64_t id,const CharacterData* saved,bool starter){
    if(!id||records_.contains(id))return false;
    if(saved&&(!std::isfinite(saved->hp)||saved->hp<=0||saved->collection_mask>127||
               (saved->stamina&&(!std::isfinite(*saved->stamina)||*saved->stamina<0))))return false;
    const auto created=characters_.create("nautilus_player");
    if(!created)return false;
    CharacterState handle;handle.id=id;handle.actor=created.value;
    auto initialize=[&](){
        const auto count=saved&&!saved->bag_names.empty()?saved->bag_names.size():profile_.bag_count;
        if(!inventory_.create_actor_bags(handle.actor,count,saved?saved->bag_slots:0,saved?saved->bag_weight_g:0))return false;
        if(saved){
            if(!inventory_.restore_loadout(handle.actor,*saved,handle.quickslots))return false;
            const auto stats=characters_.get_snapshot(handle.actor);
            if(!stats||saved->hp>stats.value.effective_attributes.max_health||
                !characters_.apply_health_delta(handle.actor,float(saved->hp-stats.value.health)))return false;
            if(saved->stamina&&(*saved->stamina>stats.value.effective_attributes.max_stamina||
                !characters_.apply_stamina_delta(handle.actor,float(*saved->stamina-stats.value.stamina))))return false;
            handle.collection_mask=saved->collection_mask;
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
std::optional<SceneAddress> CharacterDomain::residence(uint64_t id)const noexcept{
    const auto it=residences_.find(id);return it==residences_.end()?std::nullopt:std::optional<SceneAddress>{it->second};
}
bool CharacterDomain::claim_residence(uint64_t id,SceneAddress address){
    return address.universe_id&&address.scene_id&&records_.contains(id)&&residences_.emplace(id,address).second;
}
bool CharacterDomain::release_residence(uint64_t id,SceneAddress address)noexcept{
    const auto it=residences_.find(id);
    if(it==residences_.end()||it->second!=address)return false;
    residences_.erase(it);return true;
}
bool CharacterDomain::transfer_residence(uint64_t id,SceneAddress from,SceneAddress to)noexcept{
    const auto it=residences_.find(id);
    if(it==residences_.end()||it->second!=from||!to.universe_id||!to.scene_id)return false;
    it->second=to;return true;
}
void CharacterDomain::release_assets(CharacterState& handle){
    inventory_.release_actor(handle.actor);
    if(handle.wallet)economy_.release_wallet(handle.wallet);
    if(characters_.destroy(handle.actor)!=ch::CharacterError::none)throw std::logic_error("释放角色失败");
}
bool CharacterDomain::destroy(uint64_t id){
    const auto it=records_.find(id);
    if(it==records_.end()||resident(id))return false;
    release_assets(it->second);records_.erase(it);return true;
}
ActorId CharacterDomain::renew_body(uint64_t id){
    // 重生仅更换可被战斗引用的肉身实例；逻辑身份、钱包、容器、快捷栏保持。
    auto& character=records_.at(id);
    const auto old=characters_.get_snapshot(character.actor);
    if(!old)throw std::logic_error("重生角色不存在");
    const auto fresh=characters_.create("nautilus_player",old.value.faction);
    if(!fresh)throw std::runtime_error("创建重生角色失败");
    const auto old_actor=character.actor;
    InventorySystem::Recovery recovery;
    try{recovery=inventory_.release_for_respawn(old_actor);}
    catch(...){characters_.destroy(fresh.value);throw;}
    inventory_.restore_after_respawn(fresh.value,recovery);
    if(characters_.destroy(old_actor)!=ch::CharacterError::none)throw std::logic_error("销毁旧肉身失败");
    character.actor=fresh.value;return fresh.value;
}
CharacterData CharacterDomain::capture(uint64_t id)const{
    const auto& handle=records_.at(id);
    const auto stats=characters_.get_snapshot(handle.actor);
    if(!stats)throw std::logic_error("角色不存在");
    CharacterData data;
    data.gold=economy_.balance(handle.wallet);
    data.hp=stats.value.health;data.stamina=stats.value.stamina;
    data.collection_mask=handle.collection_mask;data.quickslots=handle.quickslots;
    inventory_.capture(handle.actor,data);
    return data;
}
void CharacterDomain::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    const auto parent=std::filesystem::path(path).parent_path();
    if(parent=="templates/character"){
        auto candidate=ch::load_template(root/path);
        if(!candidate||candidate.value.id!="nautilus_"+std::filesystem::path(path).stem().string()||
           characters_.replace_template(std::move(candidate.value),validate_only)!=ch::CharacterError::none)
            throw std::runtime_error("角色模板无效");
    }else if(parent=="templates/inventory"||parent=="templates/equipment"){
        inventory_.apply_template(root,path,CombatGeometry::load(root),validate_only);
    }else if(path=="templates/economy/shop.yaml"){
        economy_.apply_prices(root,validate_only);
    }else throw std::invalid_argument("不是角色资产规则");
}
}
