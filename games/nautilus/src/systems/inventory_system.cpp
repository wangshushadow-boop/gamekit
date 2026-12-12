#include <map>
#include "gamekit/composition/trade.hpp"
#include "nautilus/systems/inventory_system.hpp"
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/combat_geometry.hpp"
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
using E=inv::InventoryError;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
namespace {
template<class T> auto checked(T result){
    if(!result)throw std::runtime_error("玩家快照读取失败");
    return std::move(result.value);
}
template<size_t N> void copy_text(char (&out)[N],std::string_view text){
    if(text.size()>=N)throw std::runtime_error("玩家物品定义字段超长");
    std::copy(text.begin(),text.end(),out);
    out[text.size()]='\0';
}
static_assert(static_cast<int>(gamekit::composition::Slot::main_hand)==NAUTILUS_SLOT_MAIN_HAND);
static_assert(static_cast<int>(gamekit::composition::Slot::off_hand)==NAUTILUS_SLOT_OFF_HAND);
static_assert(static_cast<int>(gamekit::composition::Slot::head)==NAUTILUS_SLOT_HEAD);
static_assert(static_cast<int>(gamekit::composition::Slot::chest)==NAUTILUS_SLOT_CHEST);
static_assert(static_cast<int>(gamekit::composition::Slot::legs)==NAUTILUS_SLOT_LEGS);
static_assert(static_cast<int>(gamekit::composition::Slot::feet)==NAUTILUS_SLOT_FEET);
static_assert(static_cast<int>(gamekit::composition::Slot::ring)==NAUTILUS_SLOT_RING);
static_assert(gamekit::composition::slot_count==NAUTILUS_SLOT_COUNT);
}

void InventorySystem::apply_template(const std::filesystem::path& root,const std::filesystem::path& path,const CombatGeometry& geometry,bool validate_only){
    if(path=="templates/equipment/slots.yaml"){
        require(equipment_.configure(value(eq::load_layout(root/path)),validate_only),"槽位规则与已有装备不相容");
    }else if(path=="templates/equipment/catalog.yaml"){
        auto next=GearCatalog::load(root);
        require(next.size()==catalog_.size(),"gear count");
        for(size_t i=0;i<next.size();++i){
            const auto& a=next.at(i);const auto& b=catalog_.at(i);
            require(a.definition_id==b.definition_id&&a.item_file==b.item_file&&a.equipment_file==b.equipment_file,"gear identity");
            require((a.blade.empty()&&b.blade.empty())||geometry.blade(a.blade),"gear blade");
        }
        if(!validate_only)catalog_=std::move(next);
    }else if(path.parent_path()=="templates/inventory"){
        auto next=value(inv::load_template(root/path));
        auto index=catalog_.index(next.id);
        if(index>=0)require(next.max_stack==1&&path.filename()==catalog_.at(index).item_file,"gear item");
        else require(next.id=="nautilus_"+path.stem().string(),"item identity");
        require(inventory_.replace_template(std::move(next),validate_only)==E::none,"新物品定义与现有堆叠、背包重量上限或类别不相容");
    }else{
        require(path.parent_path()=="templates/equipment","equipment path");
        auto next=value(eq::load_template(root/path));const auto index=catalog_.index(next.item_definition_id);
        require(index>=0&&path.filename()==catalog_.at(index).equipment_file,"gear identity");
        require(equipment_.replace_template(std::move(next),validate_only)==gamekit::composition::EquipmentError::none,"装备标识、槽位或修正值与现有穿戴状态不相容");
    }
    if(!validate_only)++revision_;
}
void InventorySystem::load_templates(const std::filesystem::path& root){
    require(equipment_.configure(value(eq::load_layout(root/"templates/equipment/slots.yaml"))),"槽位规则无效");
    // 家园目录直接引用背包定义；作物、配方产物和套件均随配置加载。
    std::unordered_set<std::string> loaded;
    const auto load_item = [&](const std::string& id) {
        if (!loaded.insert(id).second) return;
        const auto path = root/"templates/inventory"/(id.substr(std::string_view("nautilus_").size())+".yaml");
        auto item = value(inv::load_template(path));
        require(item.id == id, "家园物品模板标识与文件名不一致");
        require(inventory_.register_template(std::move(item)) == E::none, "家园物品注册失败");
    };
    for (const auto* id : {"nautilus_berry", "nautilus_seed", "nautilus_wood", "nautilus_stone"}) load_item(id);
    for (const auto& building : config_.home.buildings) {
        load_item(building.kit_item);
        const auto item = value(inventory_.get_definition(building.kit_item));
        require(item.category == "building" || item.category == "furniture", "套件物品必须属于建筑或家具类别");
    }
    catalog_=GearCatalog::load(root);
    const auto load_material=[&](const std::string& id){if(catalog_.index(id)<0)load_item(id);};
    load_material(config_.home.healing_item);
    for(const auto& building:config_.home.buildings)if(building.production){
        load_material(building.production->recipe.input_item);
        load_material(building.production->recipe.output_item);
    }
    gear_slots_.clear();gear_slots_.reserve(catalog_.size());
    for(size_t i=0;i<catalog_.size();++i){
        const auto& row=catalog_.at(i);
        auto item=value(inv::load_template(root/"templates/inventory"/row.item_file));
        require(item.id==row.definition_id&&item.max_stack==1&&inventory_.register_template(std::move(item))==E::none,"gear item");
        auto gear=value(eq::load_template(root/"templates/equipment"/row.equipment_file));
        require(gear.item_definition_id==row.definition_id,"gear definition");
        gear_slots_.push_back(gamekit::composition::Loadouts::slot(gear.slot));
        require(equipment_.register_template(std::move(gear))==gamekit::composition::EquipmentError::none,"gear template");
    }
}
bool InventorySystem::grant_starter_items(ActorId actor){
    // 物资走现有背包接口，容量和重量约束仍然生效；失败时新宇宙构造失败。
    for(const auto& [name,count]:{std::pair{"nautilus_berry",config_.starter_berries},
        std::pair{"nautilus_seed",config_.starter_seeds},std::pair{"nautilus_wood",config_.starter_wood},
        std::pair{"nautilus_stone",config_.starter_stone},std::pair{config_.home.building(NAUTILUS_BENCH)->kit_item.c_str(),config_.starter_benches},
        std::pair{config_.home.building(NAUTILUS_CABIN)->kit_item.c_str(),config_.starter_cabins}})
        if(count&&give(actor,name,count)!=inv::InventoryError::none)return false;
    if(config_.starter_steel_tool&&give(actor,"nautilus_steel_tool",config_.starter_steel_tool)!=inv::InventoryError::none)return false;
    if(config_.starter_gear){
        // 初始物资与穿戴由目录声明，不依赖固定装备区间。
        for(uint32_t i=0;i<gear_count();++i){
            const auto& row=catalog().at(i);
            if(row.starter&&give(actor,row.definition_id,config_.starter_gear)!=inv::InventoryError::none)return false;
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
    if(slot>=slots.size())return false;
    if(item){
        const auto gear=item_gear_for(actor,item);
        if(!gear)return false;
        const auto target=gear_slot(gear-1);
        if(target!=gamekit::composition::Slot::main_hand&&target!=gamekit::composition::Slot::off_hand)return false;
        std::replace(slots.begin(),slots.end(),item,uint64_t{0});
    }
    slots[slot]=item;
    return true;
}
bool InventorySystem::restore_loadout(ActorId actor,const CharacterData& saved,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots){
    if(!restore_bags(actor,saved))return false;
    slots.fill(0);
    for(size_t i=0;i<saved.quickslots.size();++i)if(const auto item=saved.quickslots[i]){
        if(std::find(slots.begin(),slots.end(),item)!=slots.end()||
           !bind_quickslot(actor,slots,static_cast<uint32_t>(i),item))return false;
    }
    return true;
}
void InventorySystem::create_merchant(){
    merchant_bag_=value(inventory_.create(config_.merchant_slots,config_.merchant_weight_g));
    if(config_.merchant_berries)require(inventory_.add(merchant_bag_,"nautilus_berry",config_.merchant_berries)==inv::InventoryError::none,"merchant berries");
    if(config_.merchant_seeds)require(inventory_.add(merchant_bag_,"nautilus_seed",config_.merchant_seeds)==inv::InventoryError::none,"merchant seeds");
    require(inventory_.add(merchant_bag_,"nautilus_steel_tool",1)==inv::InventoryError::none,"merchant tool");
}
InventorySystem::Recovery InventorySystem::release_for_respawn(uint64_t actor){
    const auto it=actor_loadouts_.find(actor);
    if(it==actor_loadouts_.end())return {};
    const auto old_worn=it->second.worn;
    const auto items=value(equipment_.get_loadout(actor)).items;
    const auto recovery=value(inventory_.create(NAUTILUS_SLOT_COUNT,UINT64_MAX));
    for(uint32_t slot=0;slot<old_worn.size();++slot)if(old_worn[slot])
        require(equipment_.unequip_to(actor,static_cast<gamekit::composition::Slot>(slot),recovery)==gamekit::composition::EquipmentError::none,"unequip on respawn");
    require(equipment_.detach(actor)==gamekit::composition::EquipmentError::none,"detach on respawn");
    auto loadout=std::move(it->second);
    actor_loadouts_.erase(it);
    ++revision_;
    return {recovery,old_worn,items,std::move(loadout.bags),std::move(loadout.names)};
}
void InventorySystem::restore_after_respawn(uint64_t actor,const Recovery& token){
    if(!token.bag)return;
    const auto recovery=token.bag;
    const auto& old_worn=token.worn;
    require(!token.actor_bags.empty()&&!actor_loadouts_.contains(actor),"restore actor bags");
    require(equipment_.attach(actor,token.actor_bags.front())==gamekit::composition::EquipmentError::none,"reattach actor bag");
    actor_loadouts_.emplace(actor,ActorLoadout{token.actor_bags,{},token.bag_names});
    const auto recovered=value(inventory_.get_snapshot(recovery));
    for(uint32_t slot=0;slot<old_worn.size();++slot)if(old_worn[slot]){
        auto item=std::find_if(recovered.items.begin(),recovered.items.end(),[&](const auto& row){return row.id==token.items[slot]&&row.definition_id==gear_name(old_worn[slot]-1);});
        require(item!=recovered.items.end()&&equipment_.equip_from(actor,static_cast<gamekit::composition::Slot>(slot),recovery,item->id)==gamekit::composition::EquipmentError::none,"restore gear on respawn");
    }
    actor_loadouts_.at(actor).worn=old_worn;
    ++revision_;
    require(inventory_.destroy(recovery)==inv::InventoryError::none,"release recovery bag");
}
uint32_t InventorySystem::worn_for(uint64_t actor,uint32_t slot)const noexcept{
    if(slot>=NAUTILUS_SLOT_COUNT||!actor)return 0;
    const auto it=actor_loadouts_.find(actor);return it==actor_loadouts_.end()?0:it->second.worn[slot];
}
bool InventorySystem::create_actor_bags(ActorId actor,size_t count,uint32_t slots,uint64_t max_weight){
    if(!actor||!count||count>INT32_MAX||actor_loadouts_.contains(actor))return false;
    if(!slots)slots=config_.bag_slots;if(!max_weight)max_weight=config_.bag_weight_g;
    ActorLoadout candidate;
    candidate.bags.reserve(count);candidate.names.reserve(count);
    for(size_t i=0;i<count;++i)candidate.names.push_back("背包 "+std::to_string(i+1));
    auto [entry,inserted]=actor_loadouts_.try_emplace(actor);
    if(!inserted)return false;
    auto rollback=[&](){for(auto bag:candidate.bags)inventory_.destroy(bag);actor_loadouts_.erase(entry);};
    try{
        while(candidate.bags.size()<count){
            const auto bag=inventory_.create(slots,max_weight);
            if(!bag){rollback();return false;}
            candidate.bags.push_back(bag.value);
        }
        if(equipment_.attach(actor,candidate.bags.front())!=gamekit::composition::EquipmentError::none){rollback();return false;}
    }catch(...){rollback();throw;}
    entry->second=std::move(candidate);++revision_;
    return true;
}
bool InventorySystem::consume_one(ActorId actor,std::string_view item){
    return take_item(actor,item,1);
}
uint64_t InventorySystem::grant_npc_item(ActorId actor,uint32_t gear){
    if(!actor||!gear||gear>gear_count())return 0;
    auto it=actor_loadouts_.find(actor);
    if(it==actor_loadouts_.end()){
        auto bag=inventory_.create(std::max(config_.bag_slots,uint32_t(NAUTILUS_SLOT_COUNT+1)),UINT64_MAX);
        if(!bag)return 0;
        if(equipment_.attach(actor,bag.value)!=gamekit::composition::EquipmentError::none){inventory_.destroy(bag.value);return 0;}
        it=actor_loadouts_.emplace(actor,ActorLoadout{{bag.value},{},{"背包 1"}}).first;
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
    const auto slot=static_cast<uint32_t>(gear_slots_[gear-1]);
    if(worn_for(actor,slot)==gear)return true;
    if(worn_for(actor,slot))return false; // 初始化不覆盖已装备物品
    const auto item=grant_npc_item(actor,gear);
    if(!item)return false;
    if(equip_bag_item(actor,item,static_cast<int32_t>(slot))==NAUTILUS_OK)return true;
    require(inventory_.remove(actor_loadouts_.at(actor).bags.front(),item,1)==E::none,"NPC equip rollback");
    return false;
}
void InventorySystem::release_actor(uint64_t actor){
    const auto it=actor_loadouts_.find(actor);if(it==actor_loadouts_.end())return;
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
    const auto d=value(inventory_.get_definition(item));
    std::stable_partition(order.begin(),order.end(),[&](auto bag){
        const auto snapshot=value(inventory_.get_snapshot(bag));
        return std::any_of(snapshot.items.begin(),snapshot.items.end(),[&](const auto& row){return row.definition_id==item&&row.quantity<d.max_stack;});
    });
    return order;
}
inv::InventoryError InventorySystem::give(ActorId actor,std::string_view item,uint32_t quantity){
    auto error=inv::InventoryError::slots_full;
    for(auto bag:preferred_bags(actor,item)){
        error=inventory_.add(bag,item,quantity);
        if(error==inv::InventoryError::none){changed(actor,"grant",item,0,quantity);return error;}
        if(error!=inv::InventoryError::slots_full&&error!=inv::InventoryError::weight_limit)return error;
    }
    return error;
}
std::optional<std::vector<inv::InventoryManager::Debit>> InventorySystem::plan_debits(ActorId actor,std::span<const Material> materials)const{
    std::map<std::string_view,uint64_t> remaining;
    for(const auto& row:materials)remaining[row.definition]+=row.quantity;
    std::vector<inv::InventoryManager::Debit> debits;
    for(auto bag:bags_for(actor)){
        const auto snapshot=value(inventory_.get_snapshot(bag));
        for(const auto& row:snapshot.items){
            const auto it=remaining.find(row.definition_id);
            if(it==remaining.end()||!it->second)continue;
            const auto count=static_cast<uint32_t>(std::min<uint64_t>(it->second,row.quantity));
            debits.push_back({bag,row.id,count});it->second-=count;
        }
    }
    for(const auto& [definition,n]:remaining)if(n)return std::nullopt;
    return debits;
}
bool InventorySystem::consume_materials(ActorId actor,std::span<const Material> materials){
    auto debits=plan_debits(actor,materials);
    if(!debits||debits->empty())return false;
    if(inventory_.apply_batch(*debits,{})!=E::none)return false;
    ++revision_;
    if(mutation_sink_)for(const auto& material:materials)
        if(material.quantity)mutation_sink_(actor,"consume",material.definition,0,material.quantity);
    return true;
}
bool InventorySystem::take_item(ActorId actor,std::string_view definition,uint32_t quantity){
    const Material material{definition,quantity};return consume_materials(actor,std::span(&material,1));
}
uint64_t InventorySystem::worn_item_for(ActorId actor,uint32_t slot)const noexcept{
    if(slot>=NAUTILUS_SLOT_COUNT)return 0;
    const auto row=equipment_.get_loadout(actor);
    return row?row.value.items[slot]:0;
}
uint32_t InventorySystem::item_gear_for(ActorId actor,uint64_t item)const{
    if(!item)return 0;
    for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)if(worn_item_for(actor,i)==item)return worn_for(actor,i);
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
    for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)if(worn_for(actor,i)==gear)return worn_item_for(actor,i);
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
    uint32_t mask=0;for(uint32_t slot=0;slot<NAUTILUS_SLOT_COUNT;++slot){const auto gear=worn_for(actor,slot);if(gear&&gear<=32)mask|=1u<<(gear-1);}return mask;
}
nautilus_error InventorySystem::equip_bag_item(uint64_t actor,uint64_t item_id,int32_t target_slot){
    if(target_slot < -1 || target_slot >= NAUTILUS_SLOT_COUNT)return NAUTILUS_INVALID_ARGUMENT;
    if(!item_id)return NAUTILUS_DENIED;
    const auto loadout=actor_loadouts_.find(actor);
    if(loadout==actor_loadouts_.end())return NAUTILUS_INVALID_ARGUMENT;
    const auto bags=bags_for(actor);
    for(auto bag:bags)for(const auto& row:value(inventory_.get_snapshot(bag)).items)if(row.id==item_id){
        const int gear=gear_index(row.definition_id);
        if(gear<0)return NAUTILUS_INVALID_ARGUMENT;
        const auto slot=gear_slots_[gear];const auto index=static_cast<size_t>(slot);
        // 拖错槽位不得自动穿到另一个槽，也不得修改背包和属性。
        if(target_slot>=0&&static_cast<int32_t>(slot)!=target_slot)return NAUTILUS_DENIED;
        const auto result=equipment_.equip_from(actor,slot,bag,item_id);
        if(result!=gamekit::composition::EquipmentError::none)return NAUTILUS_DENIED;
        loadout->second.worn[index]=static_cast<uint32_t>(gear)+1;
        changed(actor,"equip",gear_name(static_cast<uint32_t>(gear)),item_id,1);
        return NAUTILUS_OK;
    }
    return NAUTILUS_INVALID_ARGUMENT;
}

std::span<const uint64_t> InventorySystem::bags_for(ActorId actor) const noexcept{
    const auto it=actor_loadouts_.find(actor);
    if(it==actor_loadouts_.end())return {};
    return it->second.bags;
}
const std::vector<std::string>& InventorySystem::bag_names_for(ActorId actor)const{
    return actor_loadouts_.at(actor).names;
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
        if(cell>=value(inventory_.get_snapshot(bags[bag])).max_slots)return NAUTILUS_INVALID_ARGUMENT;
        for(const auto& row:value(inventory_.get_snapshot(bags[bag])).items)if(row.slot_index==cell){
            // 目标已占用时只允许同槽兼容装备交换，绝不覆盖物品。
            const auto result=equip_bag_item(actor,row.id,static_cast<int32_t>(slot));
            swapped=result==NAUTILUS_OK;return result;
        }
    }
    for(size_t i=0;i<bags.size();++i){
        if(bag>=0&&i!=static_cast<size_t>(bag))continue;
        if(equipment_.unequip_to(actor,static_cast<gamekit::composition::Slot>(slot),bags[i],cell)==gamekit::composition::EquipmentError::none){
            actor_loadouts_.at(actor).worn[slot]=0;
            changed(actor,"unequip",{},slot,1);
            return NAUTILUS_OK;
        }
    }
    return NAUTILUS_DENIED;
}
nautilus_error InventorySystem::move_item(ActorId actor,uint64_t id,uint32_t bag,uint32_t cell){
    const auto bags=bags_for(actor);
    if(!id||bag>=bags.size()||(cell!=UINT32_MAX&&cell>=value(inventory_.get_snapshot(bags[bag])).max_slots))return NAUTILUS_INVALID_ARGUMENT;
    for(auto from:bags)for(const auto& row:value(inventory_.get_snapshot(from)).items)if(row.id==id){
        if(inventory_.move_item(from,id,bags[bag],cell)!=inv::InventoryError::none)return NAUTILUS_DENIED;
        changed(actor,"move",{},id,1);
        return NAUTILUS_OK;
    }
    return NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error InventorySystem::rename_bag(ActorId actor,uint32_t bag,std::string_view name){
    const auto it=actor_loadouts_.find(actor);
    if(it==actor_loadouts_.end()||bag>=it->second.names.size()||name.empty()||name.size()>=NAUTILUS_BAG_NAME_BYTES||
        std::all_of(name.begin(),name.end(),[](unsigned char c){return c==' ';})||
        std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))return NAUTILUS_INVALID_ARGUMENT;
    auto& old=it->second.names[bag];
    if(old!=name){old=name;changed(actor,"rename_bag",{},bag,0);}return NAUTILUS_OK;
}
bool InventorySystem::equip_definition(uint64_t actor,uint32_t gear,bool& changed){
    changed=false;
    if(gear>=gear_count())return false;
    if(worn_for(actor,static_cast<uint32_t>(gear_slots_[gear]))==gear+1)return true;
    for(auto bag:bags_for(actor))for(const auto& row:value(inventory_.get_snapshot(bag)).items)
        if(row.definition_id==gear_name(gear)){changed=equip_bag_item(actor,row.id,-1)==NAUTILUS_OK;return changed;}
    return false;
}
bool InventorySystem::restore_bags(ActorId actor,const CharacterData& player){
    const auto bags=bags_for(actor);
    ++revision_;
    std::array<bool,NAUTILUS_SLOT_COUNT> occupied{};
    std::unordered_set<uint64_t> seen;
    const auto unique=[&](uint64_t id){return id&&seen.insert(id).second;};
    for(const auto& row:player.equipped){
        const int gear=gear_index(row.definition_id);
        if(gear<0||row.slot>=occupied.size()||occupied[row.slot]||
           static_cast<uint32_t>(gear_slots_[gear])!=row.slot||!unique(row.item_id))return false;
        occupied[row.slot]=true;
    }
    for(const auto& row:player.stacks)if(!unique(row.item_id)||row.bag_index>=bags.size()||
        (gear_index(row.definition_id)>=0&&row.quantity!=1))return false;
    if(!player.bag_names.empty()){
        if(player.bag_names.size()!=bags.size())return false;
        for(uint32_t i=0;i<bags.size();++i)if(rename_bag(actor,i,player.bag_names[i])!=NAUTILUS_OK)return false;
    }
    // 仅允许向尚未发布的空角色恢复，不修改已存在的权威资产。
    for(auto bag:bags)if(!value(inventory_.get_snapshot(bag)).items.empty())return false;
    for(uint32_t slot=0;slot<NAUTILUS_SLOT_COUNT;++slot)if(worn_for(actor,slot))return false;
    if(bags.empty())return false;
    // 通过空背包临时格进入正式穿戴容器，完整实例编号保持不变。
    for(const auto& row:player.equipped){
        bool inserted=false;
        for(const auto bag:bags){
            const auto result=inventory_.restore_at(bag,row.item_id,row.definition_id,1,0);
            if(result==E::weight_limit||result==E::slots_full)continue;
            if(result!=E::none)return false;
            inserted=true;break;
        }
        if(!inserted||equip_bag_item(actor,row.item_id,row.slot)!=NAUTILUS_OK)return false;
    }
    for(const auto& row:player.stacks)
        if(inventory_.restore_at(bags[row.bag_index],row.item_id,row.definition_id,row.quantity,row.slot_index)!=E::none)return false;
    return true;
}

uint32_t InventorySystem::craft(ActorId actor,uint32_t wood,uint32_t stone,std::string_view product){
    const Material materials[]={{"nautilus_wood",wood},{"nautilus_stone",stone}};
    const auto debits=plan_debits(actor,materials);if(!debits)return NAUTILUS_NEED_MATERIALS;
    // 先扣减候选库存，再评估成品容量；失败无需补偿，也不会消耗物品实例编号。
    for(const auto bag:preferred_bags(actor,product)){
        const inv::InventoryManager::Credit credit{bag,product,1};
        const auto error=inventory_.apply_batch(*debits,std::span(&credit,1));
        if(error==E::none){changed(actor,"craft",product,0,1);return NAUTILUS_CRAFTED;}
        if(error!=E::slots_full&&error!=E::weight_limit)return NAUTILUS_TRADE_REJECTED;
    }
    return NAUTILUS_BAG_FULL;
}
nautilus_player_item InventorySystem::item_view(uint64_t id,std::string_view definition,uint32_t quantity,
    int32_t slot,int32_t bag_index,uint32_t cell) const{
    const auto d=checked(inventory_.get_definition(definition));
    nautilus_player_item row{};
    row.id=id;row.quantity=quantity;row.slot=slot;row.bag_index=bag_index;row.slot_index=cell;
    const int gear=gear_index(definition);
    row.target_slot=gear<0?-1:static_cast<int32_t>(gear_slots_[gear]);
    copy_text(row.definition_id,d.id);copy_text(row.name,d.name);copy_text(row.category,d.category);
    return row;
}
PlayerInventoryView InventorySystem::view(uint64_t actor,uint64_t gold) const{
    const auto equipment=checked(equipment_.get_loadout(actor));
    PlayerInventoryView view;
    auto& s=view.state;
    s.gold=gold;
    const auto bags=bags_for(actor);
    const auto& worn=actor_loadouts_.at(actor).worn;
    s.bag_slots=bags.empty()?0:checked(inventory_.get_snapshot(bags.front())).max_slots;s.bag_count=static_cast<uint32_t>(bags.size());
    for(uint32_t i=0;i<bags.size();++i){
        const auto bag=checked(inventory_.get_snapshot(bags[i]));
        s.bag_weight_g+=bag.weight_g;s.bag_max_weight_g+=bag.max_weight_g;s.bag_used+=static_cast<uint32_t>(bag.items.size());
        for(const auto& row:bag.items)view.items.push_back(item_view(row.id,row.definition_id,row.quantity,NAUTILUS_BAG_ITEM,static_cast<int32_t>(i),row.slot_index));
    }
    // 实例 ID 来自 EquipmentManager；定义编号由成功的装备事务更新。
    for(size_t i=0;i<equipment.items.size();++i){
        const auto id=equipment.items[i];if(!id)continue;
        if(!worn[i]||worn[i]>gear_count())throw std::runtime_error("装备定义不一致");
        view.items.push_back(item_view(id,gear_name(worn[i]-1),1,static_cast<int32_t>(i),-1,UINT32_MAX));
    }
    if(view.items.size()>std::numeric_limits<uint32_t>::max())throw std::runtime_error("物品快照过大");
    s.item_count=static_cast<uint32_t>(view.items.size());
    return view;
}

void InventorySystem::capture(ActorId actor,CharacterData& player) const{
    player.bag_names=bag_names_for(actor);
    const auto& loadout=actor_loadouts_.at(actor);
    const auto shape=value(inventory_.get_snapshot(loadout.bags.front()));
    player.bag_slots=shape.max_slots;player.bag_weight_g=shape.max_weight_g;
    for(uint32_t slot=0;slot<loadout.worn.size();++slot)if(loadout.worn[slot])
        player.equipped.push_back({std::string(gear_name(loadout.worn[slot]-1)),slot,worn_item_for(actor,slot)});
    for(uint32_t bag=0;bag<loadout.bags.size();++bag){
        const auto state=inventory_.get_snapshot(loadout.bags[bag]);
        if(!state)throw std::runtime_error("capture bag");
        for(const auto& row:state.value.items)player.stacks.push_back({row.definition_id,row.quantity,bag,row.slot_index,row.id});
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
    if(!replace_stock("nautilus_berry",0)||!replace_stock("nautilus_seed",0)||!replace_stock("nautilus_steel_tool",0))return false;
    if(!replace_stock("nautilus_berry",world.merchant_berries)||!replace_stock("nautilus_seed",world.merchant_seeds)||
       !replace_stock("nautilus_steel_tool",world.merchant_tool_stock))return false;
    return true;
}
uint32_t InventorySystem::trade(ec::EconomyManager& economy,uint64_t& request,uint64_t player_wallet,uint64_t merchant_wallet,uint32_t action,ActorId buyer){
    if(action==NAUTILUS_BUY_TOOL&&first_owned_gear_for(buyer,gear_index("nautilus_steel_tool")+1))
        return NAUTILUS_TOOL_OWNED;
    const auto item=action==NAUTILUS_BUY_SEED?"nautilus_seed":action==NAUTILUS_BUY_TOOL?"nautilus_steel_tool":"nautilus_berry";
    auto order=preferred_bags(buyer,item);
    if(action==NAUTILUS_SELL_BERRY)std::stable_partition(order.begin(),order.end(),[&](auto bag){return item_count(bag,item)>0;});
    for(auto bag:order){
        const auto e=gamekit::composition::trade(economy,inventory_,request++,"nautilus_shop",item,
            action==NAUTILUS_SELL_BERRY?ECONOMY_SELL:ECONOMY_BUY,1,player_wallet,merchant_wallet,bag,merchant_bag_);
        if(e==ECONOMY_OK){changed(buyer,action==NAUTILUS_SELL_BERRY?"sell":"buy",item,0,1);return NAUTILUS_TRADE_DONE;}
        if(e!=ECONOMY_DELIVERY_REJECTED)break;
    }
    return NAUTILUS_TRADE_REJECTED;
}

}
