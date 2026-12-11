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
std::optional<CharacterHandle> CharacterDomain::create(const CharacterData* saved,bool starter){
    if(saved&&(!std::isfinite(saved->hp)||saved->hp<=0||saved->collection_mask>127||
               (saved->stamina&&(!std::isfinite(*saved->stamina)||*saved->stamina<0))))return {};
    const auto created=characters_.create("nautilus_player");
    if(!created)return {};
    CharacterHandle handle;handle.actor=created.value;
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
    try{ready=initialize();}catch(...){destroy(handle);throw;}
    if(!ready){destroy(handle);return {};}
    return handle;
}
void CharacterDomain::destroy(CharacterHandle handle){
    if(!handle.actor)return;
    inventory_.release_actor(handle.actor);
    if(handle.wallet)economy_.release_wallet(handle.wallet);
    if(characters_.destroy(handle.actor)!=ch::CharacterError::none)throw std::logic_error("释放角色失败");
}
CharacterData CharacterDomain::capture(const CharacterHandle& handle)const{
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
