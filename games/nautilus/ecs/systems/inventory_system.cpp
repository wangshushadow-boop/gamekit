#include "nautilus/ecs/systems/inventory_system.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/rules/config_document.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "gamekit/composition/trade.hpp"
#include "gamekit/inventory/template_loader.hpp"
#include "gamekit/equipment/template_loader.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>
#include <unordered_set>
#include <span>

namespace nautilus {
namespace inv=gamekit::inventory;
namespace eq=gamekit::equipment;
namespace ec=gamekit::economy;
namespace items=business::simulation::items;
using items::Material;
using E=inv::InventoryError;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){
    require(bool(result),"Game Kit operation failed");
    return std::move(result.value);
}
bool valid_bag_name(std::string_view name){
    return !name.empty()&&name.size()<NAUTILUS_BAG_NAME_BYTES&&name.find_first_not_of(' ')!=std::string_view::npos&&
        std::none_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;});
}
template<size_t N> void copy_text(char (&out)[N],std::string_view text){
    if(text.size()>=N)throw std::runtime_error("玩家物品定义字段超长");
    std::copy(text.begin(),text.end(),out);
    out[text.size()]='\0';
}
// 七槽顺序属于 Nautilus 的存档和面板协议，通用换装事务只接收配置。
constexpr std::array<std::string_view,NAUTILUS_SLOT_COUNT> slot_names{
    "main_hand","off_hand","head","chest","legs","feet","ring"
};
using GearError=gamekit::composition::EquipmentError;
struct ItemRules {
    std::vector<inv::ItemDefinition> items;
    eq::Layout layout;
    GearCatalog catalog;
    std::vector<eq::EquipmentDefinition> gear;
    std::vector<uint32_t> slots;
};
ItemRules load_items(const std::filesystem::path& root,const Config& config){
    const auto document=load_document(root,"items");
    require(document.size()==3,"物品配置字段非法");
    const auto inventory=section(document,"inventory");
    const auto equipment=section(document,"equipment");
    require(inventory.IsMap()&&inventory.size()==4&&inventory["definitions"].IsSequence()&&
        inventory["defaults"].IsMap()&&inventory["consumable"].IsMap(),"物品目录格式非法");
    ItemRules rules;
    std::unordered_map<std::string,size_t> ids;
    for(const auto& node:inventory["definitions"]){
        auto item=inv::parse_template(node);
        require(ids.emplace(item.id,rules.items.size()).second,"物品定义重复");
        require(item.name.size()<sizeof(nautilus_player_item::name)&&item.category.size()<sizeof(nautilus_player_item::category),
            "物品名称或类别超长");
        rules.items.push_back(std::move(item));
    }
    const auto lookup=[&](const std::string& id)->const inv::ItemDefinition&{
        auto it=ids.find(id);
        if(it==ids.end())throw std::runtime_error("物品定义不存在："+id);
        return rules.items[it->second];
    };
    const auto& roles=config.items.inventory.roles;
    for(const auto* id:{&roles.berry,&roles.seed,&roles.wood,&roles.stone})lookup(*id);
    for(const auto& entry:config.starter_items)lookup(entry.id);
    lookup(config.items.inventory.consumable.healing_item);
    const auto& construction=config.industry.construction;
    // 未挂接设施的配方同样参与校验，避免首次引用时才发现物品缺失。
    for(const auto& [id,recipe]:construction.recipes){
        for(const auto& input:recipe.inputs)lookup(input.item);
        for(const auto& output:recipe.outputs)lookup(output.item);
    }
    for(const auto& building:construction.buildings){
        const auto& item=lookup(construction.kit_item(building));
        require(item.category=="building"||item.category=="furniture","套件物品必须属于建筑或家具类别");
    }

    rules.catalog=GearCatalog::parse(equipment);
    rules.layout=eq::parse_layout(equipment["layout"]);
    require(rules.layout.size()==slot_names.size(),"装备槽位数量与游戏协议不一致");
    for(size_t i=0;i<rules.layout.size();++i)
        require(rules.layout[i].name==slot_names[i],"装备槽位顺序与游戏协议不一致");
    // 穿戴规则通过物品 ID 对应目录，定义列表顺序不影响存档或运行时索引。
    rules.slots.resize(rules.catalog.size(),UINT32_MAX);
    std::array<bool,NAUTILUS_SLOT_COUNT> starter_slots{};
    for(const auto& node:equipment["definitions"]){
        auto gear=eq::parse_template(node);
        const auto index=rules.catalog.index(gear.item_definition_id);
        require(index>=0&&rules.slots[index]==UINT32_MAX,"装备规则缺少目录项或重复");
        require(lookup(gear.item_definition_id).max_stack==1,"可装备物品不可堆叠");
        const auto slot=std::find(slot_names.begin(),slot_names.end(),gear.slot);
        require(slot!=slot_names.end(),"装备槽位不存在");
        const auto number=static_cast<uint32_t>(slot-slot_names.begin());
        if(rules.catalog.at(index).starter_equip){
            require(!starter_slots[number],"初始装备槽位冲突");
            starter_slots[number]=true;
        }
        rules.slots[index]=number;
        rules.gear.push_back(std::move(gear));
    }
    require(rules.gear.size()==rules.catalog.size(),"装备目录缺少穿戴规则");
    for(const auto* id:{&config.starter_main_hand,&roles.tool,&roles.steel_tool}){
        const auto index=rules.catalog.index(*id);
        if(index<0||rules.slots[index]!=NAUTILUS_SLOT_MAIN_HAND)throw std::runtime_error("物品必须可在主手穿戴："+*id);
    }
    return rules;
}
}

void InventorySystem::apply_template(const std::filesystem::path& root,const Config& next,const CombatGeometry& geometry,bool validate_only){
    auto rules=load_items(root,next);
    require(next.items.inventory.roles==roles(),"更改物品用途需要重建会话");
    require(rules.catalog.size()==catalog_.size()&&rules.items.size()==item_count_,"增删物品或装备需要重建会话");
    for(size_t i=0;i<rules.catalog.size();++i){
        const auto& a=rules.catalog.at(i);const auto& b=catalog_.at(i);
        require(a.id==b.id,"运行时不能改变装备目录顺序");
        require((a.blade.empty()&&b.blade.empty())||geometry.blade(a.blade),"装备扫掠几何无效");
    }
    require(equipment_.validate_config(rules.layout)==GearError::none,"槽位规则与已有装备不相容");
    for(const auto& gear:rules.gear)
        require(equipment_.validate_config(gear)==GearError::none,"装备标识、槽位或修正值与现有穿戴状态不相容");

    // 同时更改多件物品的重量和背包上限时，以最终状态校验，不能逐件提交。
    inv::InventoryManager candidate(ids_);
    for(auto& item:rules.items){
        const auto old=inventory_.config(item.id);
        require(old&&old.value.category==item.category,"运行时不能改变物品标识或类别");
        require(candidate.register_template(std::move(item))==E::none,"物品定义无效");
    }
    auto state=inventory_.capture();
    for(const auto& [actor,owned]:actor_bags_){
        if(owned.npc)continue;
        for(auto id:owned.bags){
            auto& bag=state.containers.at(id);
            if(next.bag_slots!=config_.bag_slots)bag.max_slots=next.bag_slots;
            if(next.bag_weight_g!=config_.bag_weight_g)bag.max_weight_g=next.bag_weight_g;
        }
    }
    for(auto& [id,bag]:state.containers){
        bag.weight_g=0;
        for(const auto& stack:bag.items){
            require(stack.slot_index<bag.max_slots,"背包缩容会移除已占用的格位");
            const auto item=value(candidate.config(stack.definition_id));
            const uint64_t weight=uint64_t(stack.quantity)*item.unit_weight_g;
            require(weight<=bag.max_weight_g-bag.weight_g,"物品总重超过容器上限");
            bag.weight_g+=weight;
        }
    }
    require(candidate.restore(std::move(state)),"新物品定义与现有堆叠或背包容量不相容");
    if(validate_only)return;
    require(equipment_.apply_config(std::move(rules.layout))==GearError::none,"更新装备槽位失败");
    for(auto& gear:rules.gear)
        require(equipment_.apply_config(std::move(gear))==GearError::none,"更新穿戴规则失败");
    inventory_=std::move(candidate);
    catalog_=std::move(rules.catalog);
    ++revision_;
    for(auto& [actor,bags]:actor_bags_)bags.revision=revision_;
}
void InventorySystem::load_templates(const std::filesystem::path& root){
    auto rules=load_items(root,config_);
    item_count_=rules.items.size();
    for(auto& item:rules.items)
        require(inventory_.register_template(std::move(item))==E::none,"物品注册失败");
    require(equipment_.apply_config(std::move(rules.layout))==GearError::none,"槽位规则无效");
    for(auto& gear:rules.gear)
        require(equipment_.register_template(std::move(gear))==GearError::none,"装备规则注册失败");
    catalog_=std::move(rules.catalog);
    gear_slots_=std::move(rules.slots);
}
bool InventorySystem::grant_starter_items(ActorId actor){
    // 物资走现有背包接口，容量和重量约束仍然生效；失败时新宇宙构造失败。
    for(const auto& entry:config_.starter_items)
        if(give(actor,entry.id,entry.quantity)!=inv::InventoryError::none)return false;
    if(config_.starter_gear){
        // 初始物资与穿戴由目录声明，不依赖固定装备区间。
        for(uint32_t i=0;i<gear_count();++i){
            const auto& row=catalog().at(i);
            if(row.starter&&give(actor,row.id,config_.starter_gear)!=inv::InventoryError::none)return false;
        }
        bool changed=false;
        for(uint32_t i=0;i<gear_count();++i)
            if(catalog().at(i).starter_equip&&!equip_definition(actor,i,changed))return false;
    }
    // 保证初始主手物品在包内，交由玩家自行穿戴。
    const auto gear=gear_index(config_.starter_main_hand)+1;
    return first_owned_gear_for(actor,gear)||give(actor,config_.starter_main_hand)==inv::InventoryError::none;
}

bool InventorySystem::equip_starter_main_hand(ActorId actor){
    bool changed=false;
    return equip_definition(actor,gear_index(config_.starter_main_hand),changed);
}

bool InventorySystem::bind_quickslot(ActorId actor,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots,uint32_t slot,uint64_t item)const{
    const auto gear=item_gear_for(actor,item);
    return items::bind_quickslot(slots,slot,item,gear?gear_slot(gear-1):UINT32_MAX);
}
const ItemRoles& InventorySystem::roles()const noexcept{return config_.items.inventory.roles;}
void InventorySystem::create_merchant(){
    merchant_bag_=value(inventory_.create(config_.merchant_slots,config_.merchant_weight_g));
    if(config_.merchant_berries)require(inventory_.add(merchant_bag_,roles().berry,config_.merchant_berries)==inv::InventoryError::none,"merchant berries");
    if(config_.merchant_seeds)require(inventory_.add(merchant_bag_,roles().seed,config_.merchant_seeds)==inv::InventoryError::none,"merchant seeds");
    require(inventory_.add(merchant_bag_,roles().steel_tool,1)==inv::InventoryError::none,"merchant tool");
}
InventorySystem::Recovery InventorySystem::release_for_respawn(uint64_t actor){
    const auto it=actor_bags_.find(actor);
    if(it==actor_bags_.end())return {};
    // 临时容器的格号就是原槽位，避免再保存一份装备编号和实例数组。
    const auto recovery=value(inventory_.create(NAUTILUS_SLOT_COUNT,UINT64_MAX));
    for(uint32_t slot=0;slot<NAUTILUS_SLOT_COUNT;++slot)if(worn_item_for(actor,slot))
        require(equipment_.unequip_to(actor,slot,recovery,slot)==gamekit::composition::EquipmentError::none,"unequip on respawn");
    require(equipment_.detach(actor)==gamekit::composition::EquipmentError::none,"detach on respawn");
    auto detached=std::move(it->second);
    actor_bags_.erase(it);
    ++revision_;
    return {recovery,std::move(detached.bags),std::move(detached.names)};
}
void InventorySystem::restore_after_respawn(uint64_t actor,const Recovery& token){
    if(!token.bag)return;
    require(!token.actor_bags.empty()&&!actor_bags_.contains(actor),"restore actor bags");
    require(equipment_.attach(actor,token.actor_bags.front())==gamekit::composition::EquipmentError::none,"reattach actor bag");
    actor_bags_.emplace(actor,ActorBags{token.actor_bags,token.bag_names});
    const auto recovered=value(inventory_.get_snapshot(token.bag));
    for(const auto& item:recovered.items)
        require(equipment_.equip_from(actor,item.slot_index,token.bag,item.id)==gamekit::composition::EquipmentError::none,"restore gear on respawn");
    actor_bags_.at(actor).revision=++revision_;
    require(inventory_.destroy(token.bag)==inv::InventoryError::none,"release recovery bag");
}
uint32_t InventorySystem::worn_for(uint64_t actor,uint32_t slot)const noexcept{
    const auto row=equipment_.get_loadout(actor);
    if(!row||slot>=row.value.slots.size())return 0;
    const auto& entry=row.value.slots[slot];
    return entry.item?static_cast<uint32_t>(gear_index(entry.item_definition_id)+1):0;
}
bool InventorySystem::create_actor_bags(ActorId actor,size_t count,uint32_t slots,uint64_t max_weight){
    if(!actor||!count||count>INT32_MAX||actor_bags_.contains(actor))return false;
    if(!slots)slots=config_.bag_slots;if(!max_weight)max_weight=config_.bag_weight_g;
    ActorBags candidate;
    candidate.bags.reserve(count);candidate.names.reserve(count);
    for(size_t i=0;i<count;++i)candidate.names.push_back("背包 "+std::to_string(i+1));
    auto [entry,inserted]=actor_bags_.try_emplace(actor);
    if(!inserted)return false;
    auto rollback=[&](){for(auto bag:candidate.bags)inventory_.destroy(bag);actor_bags_.erase(entry);};
    try{
        while(candidate.bags.size()<count){
            const auto bag=inventory_.create(slots,max_weight);
            if(!bag){rollback();return false;}
            candidate.bags.push_back(bag.value);
        }
        if(equipment_.attach(actor,candidate.bags.front())!=gamekit::composition::EquipmentError::none){rollback();return false;}
    }catch(...){rollback();throw;}
    candidate.revision=++revision_;
    entry->second=std::move(candidate);
    return true;
}
bool InventorySystem::consume_one(ActorId actor,std::string_view item){
    return take_item(actor,item,1);
}
uint64_t InventorySystem::grant_npc_item(ActorId actor,uint32_t gear){
    if(!actor||!gear||gear>gear_count())return 0;
    auto it=actor_bags_.find(actor);
    if(it==actor_bags_.end()){
        auto bag=inventory_.create(std::max(config_.bag_slots,uint32_t(NAUTILUS_SLOT_COUNT+1)),UINT64_MAX);
        if(!bag)return 0;
        if(equipment_.attach(actor,bag.value)!=gamekit::composition::EquipmentError::none){inventory_.destroy(bag.value);return 0;}
        it=actor_bags_.emplace(actor,ActorBags{{bag.value},{"背包 1"},true}).first;
    }
    const auto bag=it->second.bags.front();
    const auto definition=gear_name(gear-1);
    const auto before=value(inventory_.get_snapshot(bag));
    if(inventory_.add(bag,definition,1)!=E::none)return 0;
    const auto after=value(inventory_.get_snapshot(bag));
    for(const auto& item:after.items)if(item.definition_id==definition&&
        std::none_of(before.items.begin(),before.items.end(),[&](const auto& old){return old.id==item.id;}))return item.id;
    throw std::logic_error("NPC item missing");
}
bool InventorySystem::equip_npc(uint64_t actor,uint32_t gear){
    if(!actor||!gear||gear>gear_count())return false;
    const auto slot=gear_slots_[gear-1];
    if(worn_for(actor,slot)==gear)return true;
    if(worn_for(actor,slot))return false; // 初始化不覆盖已装备物品
    const auto item=grant_npc_item(actor,gear);
    if(!item)return false;
    if(equip_bag_item(actor,item,static_cast<int32_t>(slot))==NAUTILUS_OK)return true;
    require(inventory_.remove(actor_bags_.at(actor).bags.front(),item,1)==E::none,"NPC equip rollback");
    return false;
}
void InventorySystem::release_actor(uint64_t actor){
    const auto it=actor_bags_.find(actor);if(it==actor_bags_.end())return;
    const auto recovery=release_for_respawn(actor);
    auto discard=[&](uint64_t bag){
        for(const auto& item:value(inventory_.get_snapshot(bag)).items)
            require(inventory_.remove(bag,item.id,item.quantity)==E::none,"discard actor item");
        require(inventory_.destroy(bag)==E::none,"discard actor bag");
    };
    discard(recovery.bag);
    for(auto bag:recovery.actor_bags)discard(bag);
}
uint32_t InventorySystem::item_count(uint64_t bag,std::string_view definition) const {
    uint64_t total=0;
    for(const auto& item:value(inventory_.get_snapshot(bag)).items)if(item.definition_id==definition)total+=item.quantity;
    require(total<=std::numeric_limits<uint32_t>::max(),"item count overflow");return static_cast<uint32_t>(total);
}
uint32_t InventorySystem::owned_count(ActorId actor,std::string_view definition) const{
    uint64_t total=0;for(auto bag:bags_for(actor))total+=item_count(bag,definition);
    require(total<=UINT32_MAX,"player item count overflow");return static_cast<uint32_t>(total);
}
std::vector<uint64_t> InventorySystem::preferred_bags(ActorId actor,std::string_view item) const{
    const auto bags=bags_for(actor);
    std::vector<uint64_t> order(bags.begin(),bags.end());
    // 优先未满的同种堆，再尝试其余背包；同优先级保持玩家顺序。
    const auto d=value(inventory_.config(item));
    std::stable_partition(order.begin(),order.end(),[&](auto bag){
        return value(inventory_.get_snapshot(bag)).can_stack(d);
    });
    return order;
}
items::InventoryView InventorySystem::inventory_view(ActorId actor)const{
    const auto bags=bags_for(actor);
    if(bags.empty())return {};
    const auto equipment=value(equipment_.get_loadout(actor));
    items::InventoryView view{actor,bag_revision(actor),{},{equipment.slots.begin(),equipment.slots.end()}};
    view.bags.reserve(bags.size());
    for(auto bag:bags)view.bags.push_back(value(inventory_.get_snapshot(bag)));
    return view;
}
E InventorySystem::apply_items(ActorId actor,items::Changes changes,const inv::Commit& commit){
    const auto view=inventory_view(actor);
    const auto result=items::plan_items(view,changes,view.revision,[&](auto id){return inventory_.config(id);});
    if(!result)return result.error;
    const auto& plan=result.value;
    if(!plan.current(actor,bag_revision(actor)))return E::invalid_argument;
    if(!plan.delivery)return inventory_.apply_batch(plan.debits,{},commit);
    const auto& product=*plan.delivery;
    const inv::Credit credit{product.bag,product.definition,product.quantity};
    return inventory_.apply_batch(plan.debits,std::span(&credit,1),commit);
}
E InventorySystem::give(ActorId actor,std::string_view item,uint32_t quantity,const inv::Commit& commit){
    const auto error=apply_items(actor,{{},Material{item,quantity}},commit);
    if(error==E::none)changed(actor,AssetWriteScope::character_and_scene,"grant",item,0,quantity);
    return error;
}
bool InventorySystem::has_materials(ActorId actor,std::span<const Material> materials)const{
    const auto view=inventory_view(actor);
    return bool(items::plan_items(view,{materials,{}},view.revision));
}
bool InventorySystem::deliver(ActorId seller,ActorId buyer,Material material,const inv::Commit& settle){
    if(seller==buyer||!material.quantity)return false;
    const auto source=inventory_view(seller),target=inventory_view(buyer);
    const auto debit=items::plan_items(source,{{&material,1},{}},source.revision);
    const auto credit=items::plan_items(target,{{},material},target.revision,[&](auto id){return inventory_.config(id);});
    if(!debit||!credit||!credit.value.delivery)return false;
    const auto& dst=*credit.value.delivery;
    const inv::Credit product{dst.bag,dst.definition,dst.quantity};
    // 双方容器在同一库存事务内先验算，资金转移成功后再一起发布。
    if(inventory_.apply_batch(debit.value.debits,{&product,1},settle)!=E::none)return false;
    changed(seller,AssetWriteScope::character_and_scene,"sell",material.definition,0,material.quantity);
    changed(buyer,AssetWriteScope::character_and_scene,"buy",material.definition,0,material.quantity);
    return true;
}
bool InventorySystem::consume_materials(ActorId actor,std::span<const Material> materials,const inv::Commit& commit){
    if(apply_items(actor,{materials,{}},commit)!=E::none)return false;
    actor_bags_.at(actor).revision=++revision_;
    if(mutation_sink_)for(const auto& material:materials)
        if(material.quantity)mutation_sink_(actor,AssetWriteScope::character_and_scene,"consume",material.definition,0,material.quantity);
    return true;
}
bool InventorySystem::take_item(ActorId actor,std::string_view definition,uint32_t quantity,const inv::Commit& commit){
    const Material material{definition,quantity};return consume_materials(actor,std::span(&material,1),commit);
}
uint64_t InventorySystem::worn_item_for(ActorId actor,uint32_t slot)const noexcept{
    if(slot>=NAUTILUS_SLOT_COUNT)return 0;
    const auto row=equipment_.get_loadout(actor);
    return row?row.value.slots[slot].item:0;
}
uint32_t InventorySystem::item_gear_for(ActorId actor,uint64_t item)const{
    if(!item)return 0;
    const auto equipped=equipment_.get_loadout(actor);
    if(equipped)for(const auto& entry:equipped.value.slots)
        if(entry.item==item)return static_cast<uint32_t>(gear_index(entry.item_definition_id)+1);
    auto inspect=[&](uint64_t bag)->uint32_t{
        for(const auto& row:value(inventory_.get_snapshot(bag)).items)if(row.id==item){
            const auto gear=gear_index(row.definition_id);return gear<0?0:static_cast<uint32_t>(gear+1);
        }
        return 0;
    };
    for(auto bag:bags_for(actor))if(auto gear=inspect(bag))return gear;
    return 0;
}
uint64_t InventorySystem::first_owned_gear_for(ActorId actor,uint32_t gear)const{
    if(!gear||gear>gear_count())return 0;
    const auto equipped=equipment_.get_loadout(actor);
    if(equipped){
        const auto& entry=equipped.value.slots[gear_slot(gear-1)];
        if(entry.item_definition_id==gear_name(gear-1))return entry.item;
    }
    const auto inspect=[&](uint64_t bag)->uint64_t{
        for(const auto& row:value(inventory_.get_snapshot(bag)).items)if(row.definition_id==gear_name(gear-1))return row.id;
        return 0;
    };
    for(auto bag:bags_for(actor))if(auto item=inspect(bag))return item;
    return 0;
}
bool InventorySystem::owns_definition(ActorId actor,std::string_view definition)const{
    const auto gear=gear_index(definition);
    return gear>=0&&first_owned_gear_for(actor,static_cast<uint32_t>(gear+1))!=0;
}
uint32_t InventorySystem::equipment_mask(ActorId actor) const noexcept{
    const auto equipped=equipment_.get_loadout(actor);
    if(!equipped)return 0;
    uint32_t mask=0;
    for(const auto& entry:equipped.value.slots)if(entry.item){
        const int index=gear_index(entry.item_definition_id);
        if(index>=0&&index<32)mask|=1u<<index;
    }
    return mask;
}
nautilus_error InventorySystem::equip_bag_item(uint64_t actor,uint64_t item_id,int32_t target_slot){
    if(target_slot < -1 || target_slot >= NAUTILUS_SLOT_COUNT)return NAUTILUS_INVALID_ARGUMENT;
    if(!item_id)return NAUTILUS_DENIED;
    for(auto bag:bags_for(actor)){
        const auto state=value(inventory_.get_snapshot(bag));
        if(const auto* item=state.find_item(item_id))return equip_from_bag(actor,bag,*item,target_slot);
    }
    return NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error InventorySystem::equip_from_bag(ActorId actor,uint64_t bag,const inv::ItemInstance& item,int32_t target_slot){
    const auto gear=gear_index(item.definition_id);
    if(gear<0)return NAUTILUS_INVALID_ARGUMENT;
    const auto slot=gear_slots_[gear];
    if(!items::can_equip(item,slot,target_slot))return NAUTILUS_DENIED;
    if(equipment_.equip_from(actor,slot,bag,item.id)!=gamekit::composition::EquipmentError::none)return NAUTILUS_DENIED;
    changed(actor,AssetWriteScope::character,"equip",item.definition_id,item.id,1);
    return NAUTILUS_OK;
}

std::span<const uint64_t> InventorySystem::bags_for(ActorId actor) const noexcept{
    const auto it=actor_bags_.find(actor);
    if(it==actor_bags_.end())return {};
    return it->second.bags;
}
const std::vector<std::string>& InventorySystem::bag_names_for(ActorId actor)const{
    return actor_bags_.at(actor).names;
}
bool InventorySystem::valid_unequip_arguments(ActorId actor,uint32_t slot,int32_t bag,uint32_t cell) const noexcept{
    return slot<NAUTILUS_SLOT_COUNT&&bag>=-1&&bag<static_cast<int32_t>(bags_for(actor).size())&&(bag>=0||cell==UINT32_MAX);
}
nautilus_error InventorySystem::unequip_slot(uint64_t actor,uint32_t slot,int32_t bag,uint32_t cell,bool& swapped){
    swapped=false;
    if(!valid_unequip_arguments(actor,slot,bag,cell))return NAUTILUS_INVALID_ARGUMENT;
    if(!worn_for(actor,slot))return NAUTILUS_DENIED;
    const auto bags=bags_for(actor);
    if(bag>=0&&cell!=UINT32_MAX){
        const auto state=value(inventory_.get_snapshot(bags[bag]));
        if(cell>=state.max_slots)return NAUTILUS_INVALID_ARGUMENT;
        for(const auto& row:state.items)if(row.slot_index==cell){
            // 目标已占用时只允许同槽兼容装备交换，绝不覆盖物品。
            const auto result=equip_from_bag(actor,bags[bag],row,static_cast<int32_t>(slot));
            swapped=result==NAUTILUS_OK;return result;
        }
    }
    for(size_t i=0;i<bags.size();++i){
        if(bag>=0&&i!=static_cast<size_t>(bag))continue;
        if(equipment_.unequip_to(actor,slot,bags[i],cell)==gamekit::composition::EquipmentError::none){
            changed(actor,AssetWriteScope::character,"unequip",{},slot,1);
            return NAUTILUS_OK;
        }
    }
    return NAUTILUS_DENIED;
}
nautilus_error InventorySystem::move_item(ActorId actor,uint64_t id,uint32_t bag,uint32_t cell){
    const auto bags=bags_for(actor);
    if(!id||bag>=bags.size())return NAUTILUS_INVALID_ARGUMENT;
    const auto target=value(inventory_.get_snapshot(bags[bag]));
    if(cell!=UINT32_MAX&&cell>=target.max_slots)return NAUTILUS_INVALID_ARGUMENT;
    const auto* local=target.find_item(id);
    if(local&&local->slot_index==cell)return NAUTILUS_OK;
    auto source=target.id;
    if(!local){
        const auto it=std::find_if(bags.begin(),bags.end(),[&](auto from){
            if(from==target.id)return false;
            const auto state=value(inventory_.get_snapshot(from));
            return state.find_item(id)!=nullptr;
        });
        if(it==bags.end())return NAUTILUS_INVALID_ARGUMENT;
        source=*it;
    }
    if(inventory_.move_item(source,id,target.id,cell)!=E::none)return NAUTILUS_DENIED;
    changed(actor,AssetWriteScope::character,"move",{},id,1);
    return NAUTILUS_OK;
}
nautilus_error InventorySystem::rename_bag(ActorId actor,uint32_t bag,std::string_view name){
    const auto it=actor_bags_.find(actor);
    if(it==actor_bags_.end()||bag>=it->second.names.size()||!valid_bag_name(name))return NAUTILUS_INVALID_ARGUMENT;
    auto& old=it->second.names[bag];
    if(old!=name){old=name;changed(actor,AssetWriteScope::character,"rename_bag",{},bag,0);}return NAUTILUS_OK;
}
bool InventorySystem::equip_definition(uint64_t actor,uint32_t gear,bool& changed){
    changed=false;
    if(gear>=gear_count())return false;
    if(worn_for(actor,gear_slots_[gear])==gear+1)return true;
    for(auto bag:bags_for(actor))for(const auto& row:value(inventory_.get_snapshot(bag)).items)
        if(row.definition_id==gear_name(gear)){changed=equip_from_bag(actor,bag,row,-1)==NAUTILUS_OK;return changed;}
    return false;
}
bool InventorySystem::restore_loadout(ActorId actor,const CharacterData& player,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots){
    const auto bags=bags_for(actor);
    // 角色域负责丢弃失败的候选。已装有物品的角色不能被恢复流程改名或覆盖。
    if(bags.empty())return false;
    const auto loadout=value(equipment_.get_loadout(actor));
    for(const auto& slot:loadout.slots)if(slot.item)return false;
    for(auto bag:bags)if(!value(inventory_.get_snapshot(bag)).items.empty())return false;
    if(!player.bag_names.empty()&&(player.bag_names.size()!=bags.size()||
        !std::ranges::all_of(player.bag_names,valid_bag_name)))return false;
    std::array<bool,NAUTILUS_SLOT_COUNT> occupied{};
    std::unordered_set<uint64_t> seen;
    const auto unique=[&](uint64_t id){return id&&seen.insert(id).second;};
    for(const auto& row:player.equipped){
        const int gear=gear_index(row.definition_id);
        if(gear<0||row.slot>=occupied.size()||occupied[row.slot]||
           gear_slots_[gear]!=row.slot||!unique(row.item_id))return false;
        occupied[row.slot]=true;
    }
    for(const auto& row:player.stacks)if(!unique(row.item_id)||row.bag_index>=bags.size()||
        (gear_index(row.definition_id)>=0&&row.quantity!=1))return false;
    // 同一角色的所有背包容量相同，用首包的空格恢复装备，保留原始实例编号。
    for(const auto& row:player.equipped){
        if(inventory_.restore_at(bags.front(),row.item_id,row.definition_id,1,0)!=E::none||
           equipment_.equip_from(actor,row.slot,bags.front(),row.item_id)!=gamekit::composition::EquipmentError::none)return false;
    }
    for(const auto& row:player.stacks)
        if(inventory_.restore_at(bags[row.bag_index],row.item_id,row.definition_id,row.quantity,row.slot_index)!=E::none)return false;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> bindings{};
    for(uint32_t i=0;i<player.quickslots.size();++i)if(const auto item=player.quickslots[i]){
        if(std::find(bindings.begin(),bindings.end(),item)!=bindings.end()||!bind_quickslot(actor,bindings,i,item))return false;
    }
    if(!player.bag_names.empty())actor_bags_.at(actor).names=player.bag_names;
    slots=bindings;
    actor_bags_.at(actor).revision=++revision_;
    return true;
}

uint32_t InventorySystem::craft(ActorId actor,const gamekit::production::ProductionPlan& plan){
    if(!plan.valid()||plan.duration_ms||plan.outputs.size()!=1)return NAUTILUS_INVALID_ARGUMENT;
    const auto& product=plan.outputs.front();
    std::vector<Material> materials;
    materials.reserve(plan.inputs.size());
    for(const auto& input:plan.inputs)materials.push_back({input.item,input.quantity});
    const auto error=apply_items(actor,{materials,Material{product.item,product.quantity}});
    if(error==E::insufficient_quantity)return NAUTILUS_NEED_MATERIALS;
    if(error==E::slots_full||error==E::weight_limit)return NAUTILUS_BAG_FULL;
    if(error!=E::none)return NAUTILUS_TRADE_REJECTED;
    changed(actor,AssetWriteScope::character_and_scene,"craft",product.item,0,product.quantity);
    return NAUTILUS_CRAFTED;
}
nautilus_player_item InventorySystem::item_view(uint64_t id,std::string_view definition,uint32_t quantity,
    int32_t slot,int32_t bag_index,uint32_t cell) const{
    const auto d=value(inventory_.config(definition));
    nautilus_player_item row{};
    row.id=id;row.quantity=quantity;row.slot=slot;row.bag_index=bag_index;row.slot_index=cell;
    const int gear=gear_index(definition);
    row.target_slot=gear<0?-1:static_cast<int32_t>(gear_slots_[gear]);
    copy_text(row.definition_id,d.id);copy_text(row.name,d.name);copy_text(row.category,d.category);
    return row;
}
PlayerInventoryView InventorySystem::view(uint64_t actor,uint64_t gold) const{
    const auto equipment=value(equipment_.get_loadout(actor));
    PlayerInventoryView view;
    auto& s=view.state;
    s.gold=gold;
    const auto bags=bags_for(actor);
    s.bag_count=static_cast<uint32_t>(bags.size());
    for(uint32_t i=0;i<bags.size();++i){
        const auto bag=value(inventory_.get_snapshot(bags[i]));
        if(i==0)s.bag_slots=bag.max_slots;
        s.bag_weight_g+=bag.weight_g;s.bag_max_weight_g+=bag.max_weight_g;s.bag_used+=static_cast<uint32_t>(bag.items.size());
        for(const auto& row:bag.items)view.items.push_back(item_view(row.id,row.definition_id,row.quantity,NAUTILUS_BAG_ITEM,static_cast<int32_t>(i),row.slot_index));
    }
    for(size_t i=0;i<equipment.slots.size();++i){
        const auto& entry=equipment.slots[i];
        if(entry.item)view.items.push_back(item_view(entry.item,entry.item_definition_id,1,static_cast<int32_t>(i),-1,UINT32_MAX));
    }
    if(view.items.size()>std::numeric_limits<uint32_t>::max())throw std::runtime_error("物品快照过大");
    s.item_count=static_cast<uint32_t>(view.items.size());
    return view;
}

void InventorySystem::capture(ActorId actor,CharacterData& player) const{
    const auto& owned=actor_bags_.at(actor);
    player.bag_names=owned.names;
    player.equipped.clear();
    player.stacks.clear();
    const auto equipment=value(equipment_.get_loadout(actor));
    for(uint32_t slot=0;slot<equipment.slots.size();++slot){
        const auto& entry=equipment.slots[slot];
        if(entry.item)player.equipped.push_back({entry.item_definition_id,slot,entry.item});
    }
    for(uint32_t bag=0;bag<owned.bags.size();++bag){
        const auto state=value(inventory_.get_snapshot(owned.bags[bag]));
        if(bag==0){player.bag_slots=state.max_slots;player.bag_weight_g=state.max_weight_g;}
        for(const auto& row:state.items)player.stacks.push_back({row.definition_id,row.quantity,bag,row.slot_index,row.id});
    }
}
bool InventorySystem::restore_merchant_stock(const PlanetProgress& world){
    auto replace_stock=[&](std::string_view item,uint32_t count){
        const auto old=inventory_.get_snapshot(merchant_bag_);
        if(!old)return false;
        for(const auto& row:old.value.items)if(row.definition_id==item)
            if(inventory_.remove(merchant_bag_,row.id,row.quantity)!=E::none)return false;
        return !count||inventory_.add(merchant_bag_,item,count)==E::none;
    };
    // 先清空两类库存，避免恢复过程中暂时超出容量。
    if(!replace_stock(roles().berry,0)||!replace_stock(roles().seed,0)||!replace_stock(roles().steel_tool,0))return false;
    if(!replace_stock(roles().berry,world.merchant_berries)||!replace_stock(roles().seed,world.merchant_seeds)||
       !replace_stock(roles().steel_tool,world.merchant_tool_stock))return false;
    return true;
}
bool InventorySystem::trade(ActorId actor,ec::EconomyManager& economy,ec::TradeRequest request){
    const auto item=request.item_definition_id;
    const bool selling=request.operation==ECONOMY_SELL;
    auto order=preferred_bags(actor,item);
    if(selling)std::stable_partition(order.begin(),order.end(),[&](auto bag){return item_count(bag,item)>0;});
    request.merchant.delivery_ref=merchant_bag_;
    // 同一请求只在交付被拒绝、尚未记账时尝试下一个背包。
    for(auto bag:order){
        request.player.delivery_ref=bag;
        const auto result=gamekit::composition::trade(economy,inventory_,request);
        if(result==ECONOMY_OK){
            changed(actor,AssetWriteScope::character_and_scene,selling?"sell":"buy",item,0,request.quantity);
            return true;
        }
        if(result!=ECONOMY_DELIVERY_REJECTED)break;
    }
    return false;
}
}
