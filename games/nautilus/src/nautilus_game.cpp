#include "nautilus/nautilus_game.hpp"
#include "gamekit/character/template_loader.hpp"
#include "gamekit/inventory/template_loader.hpp"
#include "gamekit/equipment/template_loader.hpp"
#include "gamekit/combat/template_loader.hpp"
#include "gamekit/ai/template_loader.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>

namespace nautilus {
namespace ch=gamekit::character;
namespace inv=gamekit::inventory;
namespace eq=gamekit::equipment;
namespace co=gamekit::combat;
namespace ai=gamekit::ai;
namespace ec=gamekit::economy;
namespace {
constexpr size_t max_bushes=4096;
constexpr uint64_t max_friendship=9007199254740991ULL; // 客户端可精确表示的整数上限
constexpr const char* kinds[]={"player","rabbit","beast"};
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
Game::Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style)
    :config_(load_config(root/"world.yaml")),attack_definitions_(load_attack_definitions(root/"templates/combat/actions.yaml")),planet_(root,style,seed,config_.radius),rng_(seed),player_id_(player_id),planet_id_(planet_id),climate_(load_planet_climate(root,style)){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    for(auto kind:kinds) {
        auto d=value(ch::load_template(root/"templates/character"/(std::string(kind)+".yaml")));
        require(characters_.register_template(std::move(d))==ch::CharacterError::none,"character template");
    }
    for(auto name:{"berry","seed","wood","stone","bench","cabin"}) {
        auto d=value(inv::load_template(root/"templates/inventory"/(std::string(name)+".yaml")));
        require(inventory_.register_template(std::move(d))==inv::InventoryError::none,"item template");
    }
    for(uint32_t i=0;i<gear_names.size();++i){
        const auto name=std::string(gear_names[i].substr(9));
        auto item=value(inv::load_template(root/"templates/inventory"/(name+".yaml")));
        require(item.id==gear_names[i]&&inventory_.register_template(std::move(item))==inv::InventoryError::none,"gear item");
        auto gear=value(eq::load_template(root/"templates/equipment"/(name+".yaml")));
        require(gear.item_definition_id==gear_names[i],"gear definition");
        gear_slots_[i]=gear.slot;
        require(equipment_.register_template(std::move(gear))==eq::EquipmentError::none,"gear template");
    }
    auto market=value(ec::load_template(root/"templates/economy/shop.yaml"));
    require(economy_.register_currency(market.currency_id)==ECONOMY_OK,"currency");
    player_wallet_=value(economy_.create_wallet(market.currency_id));
    merchant_wallet_=value(economy_.create_wallet(market.currency_id));
    require(economy_.register_market(std::move(market))==ECONOMY_OK,"market");
    if(config_.player_gold)require(economy_.deposit(next_request_++,player_wallet_,config_.player_gold)==ECONOMY_OK,"player gold");
    if(config_.merchant_gold)require(economy_.deposit(next_request_++,merchant_wallet_,config_.merchant_gold)==ECONOMY_OK,"merchant gold");
    merchant_bag_=value(inventory_.create(config_.merchant_slots,config_.merchant_weight_g));
    if(config_.merchant_berries)require(inventory_.add(merchant_bag_,"nautilus_berry",config_.merchant_berries)==inv::InventoryError::none,"merchant berries");
    if(config_.merchant_seeds)require(inventory_.add(merchant_bag_,"nautilus_seed",config_.merchant_seeds)==inv::InventoryError::none,"merchant seeds");
    require(inventory_.add(merchant_bag_,"nautilus_steel_tool",1)==inv::InventoryError::none,"merchant tool");
    rule_=value(co::load_template(root/"combat.yaml")).rule;
    bow_rule_=value(co::load_template(root/"templates/combat/bow.yaml")).rule;
    forage_rule_=value(ai::load_template(root/"templates/ai/forage.yaml")).rule;
    follow_rule_=value(ai::load_template(root/"templates/ai/follow.yaml")).rule;
    for(uint32_t i=0;i<config_.bag_count;++i){
        bags_.push_back(value(inventory_.create(config_.bag_slots,config_.bag_weight_g)));
        bag_names_.push_back("背包 "+std::to_string(i+1));
    }
    require(add_player("nautilus_tool",1)==inv::InventoryError::none,"create tool");
    actors_[0].id=create_actor(NAUTILUS_PLAYER);
    require(equip_definition(NAUTILUS_GEAR_TOOL),"initial tool");
    const double x[]={1,4,7},z[]={-3,-6,-8};
    for(size_t i=1;i<actors_.size();++i){
        auto& a=actors_[i];a.kind=i==1?NAUTILUS_RABBIT:NAUTILUS_BEAST;
        a.pose=a.nest=place(x[i-1],z[i-1],config_.radius);a.id=create_actor(a.kind);
    }
    bushes_.push_back({place(0,-1.7,config_.radius).p,0});
    rock_=place(4,-9,config_.radius).p;home_=place(-3,-2,config_.radius).p;
    init_home();init_scenery();spawn_wildlife();refresh_obstacles();
}
void Game::grant_starter_items(){
    // 物资走现有背包接口，容量和重量约束仍然生效；失败时新宇宙构造失败。
    for(const auto& [name,count]:{std::pair{"nautilus_berry",config_.starter_berries},
        std::pair{"nautilus_seed",config_.starter_seeds},std::pair{"nautilus_wood",config_.starter_wood},
        std::pair{"nautilus_stone",config_.starter_stone},std::pair{"nautilus_bench",config_.starter_benches},
        std::pair{"nautilus_cabin",config_.starter_cabins}})
        if(count)require(add_player(name,count)==inv::InventoryError::none,"starter inventory capacity");
    if(config_.starter_steel_tool)
        require(add_player("nautilus_steel_tool",config_.starter_steel_tool)==inv::InventoryError::none,"starter tool capacity");
    if(config_.starter_gear){
        // 全套装备发放后穿戴六个非主手槽；其余备用装备留在背包。
        for(uint32_t i=NAUTILUS_GEAR_SWORD;i<NAUTILUS_GEAR_COUNT;++i)
            require(add_player(gear_names[i],config_.starter_gear)==inv::InventoryError::none,"starter gear capacity");
        for(uint32_t i=NAUTILUS_GEAR_SHIELD;i<=NAUTILUS_GEAR_RING;++i)
            require(equip_definition(i),"starter gear equip");
    }
    // 新家园默认主手由配置决定。已发放的剑直接装备，普通工具原实例回到背包。
    // 即使关闭额外装备套装，也保证指定的初始主手存在且不重复发放。
    const int main=gear_index(config_.starter_main_hand);
    require(main>=0&&gear_slots_[main]==eq::Slot::main_hand,"starter main hand");
    if(!equip_definition(static_cast<uint32_t>(main))){
        require(add_player(config_.starter_main_hand,1)==inv::InventoryError::none,"starter main hand item");
        require(equip_definition(static_cast<uint32_t>(main)),"starter main hand equip");
    }
}

uint64_t Game::create_actor(uint32_t kind){
    auto id=value(characters_.create(std::string("nautilus_")+kinds[kind]));
    if(kind==NAUTILUS_PLAYER){
        require(equipment_.attach(id,bags_.front())==eq::EquipmentError::none,"attach tool bag");

    }
    return id;
}
void Game::respawn(size_t index){
    auto& a=actors_[index];
    // 完整会话拥有各模块；死亡实例不复活，工具仍保留原物品 ID。
    const auto old_worn=worn_;
    uint64_t recovery=0;
    if(index==0){
        // 临时回收容器不对玩家开放；即使三个背包全满，复活也不丢装备。
        recovery=value(inventory_.create(NAUTILUS_SLOT_COUNT,UINT64_MAX));
        for(uint32_t slot=0;slot<worn_.size();++slot)if(worn_[slot])
            require(equipment_.unequip_to(a.id,static_cast<eq::Slot>(slot),recovery)==eq::EquipmentError::none,"unequip on respawn");
        worn_.fill(0);
        require(equipment_.detach(a.id)==eq::EquipmentError::none,"detach tool bag");
    }
    require(characters_.destroy(a.id)==ch::CharacterError::none,"destroy actor");
    a.id=create_actor(a.kind);a.pose=a.nest;a.mode=NAUTILUS_IDLE;a.timer=0;
    a.hit_stun=a.hit_stun_cooldown=a.push_remaining_m=a.push_remaining_s=a.poise_damage=0;
    if(index==0){
        cancel_attack();buffered_dodge_.reset();height_=vertical_speed_=0;guard_stun_=counter_left_=0;dodge_elapsed_=-1;stance_=NAUTILUS_WALK;
        guard_held_=perfect_guard_used_=false;guard_age_=stamina_regen_delay_=0;jump_charge_s_=0;
        const auto recovered=value(inventory_.get_snapshot(recovery));
        for(uint32_t slot=0;slot<old_worn.size();++slot)if(old_worn[slot]){
            auto item=std::find_if(recovered.items.begin(),recovered.items.end(),[&](const auto& row){return row.definition_id==gear_names[old_worn[slot]-1];});
            require(item!=recovered.items.end()&&equipment_.equip_from(a.id,static_cast<eq::Slot>(slot),recovery,item->id)==eq::EquipmentError::none,"restore gear on respawn");
        }
        worn_=old_worn;
        require(inventory_.destroy(recovery)==inv::InventoryError::none,"release recovery bag");
    }
}
uint32_t Game::item_count(uint64_t bag,std::string_view definition) const {
    uint64_t total=0;
    for(const auto& item:value(inventory_.get_snapshot(bag)).items)if(item.definition_id==definition)total+=item.quantity;
    require(total<=std::numeric_limits<uint32_t>::max(),"item count overflow");return static_cast<uint32_t>(total);
}
uint32_t Game::player_item_count(std::string_view definition) const{
    uint64_t total=0;for(auto bag:bags_)total+=item_count(bag,definition);
    require(total<=UINT32_MAX,"player item count overflow");return static_cast<uint32_t>(total);
}
std::vector<uint64_t> Game::preferred_bags(std::string_view item) const{
    auto order=bags_;
    // 优先未满的同种堆，再尝试其余背包；同优先级保持玩家顺序。
    const auto d=value(inventory_.get_definition(item));
    std::stable_partition(order.begin(),order.end(),[&](auto bag){
        const auto snapshot=value(inventory_.get_snapshot(bag));
        return std::any_of(snapshot.items.begin(),snapshot.items.end(),[&](const auto& row){return row.definition_id==item&&row.quantity<d.max_stack;});
    });
    return order;
}
inv::InventoryError Game::add_player(std::string_view item,uint32_t quantity){
    auto error=inv::InventoryError::slots_full;
    for(auto bag:preferred_bags(item)){
        error=inventory_.add(bag,item,quantity);
        if(error==inv::InventoryError::none)return error;
        if(error!=inv::InventoryError::slots_full&&error!=inv::InventoryError::weight_limit)return error;
    }
    return error;
}
uint32_t Game::berries() const{return player_item_count("nautilus_berry");}
bool Game::add_berry(uint32_t quantity){return add_player("nautilus_berry",quantity)==inv::InventoryError::none;}
bool Game::take_item(std::string_view definition){
    for(auto bag:bags_)for(const auto& item:value(inventory_.get_snapshot(bag)).items)if(item.definition_id==definition){
        require(inventory_.remove(bag,item.id,1)==inv::InventoryError::none,"consume item");return true;
    }
    return false;
}
bool Game::take_berry(){return take_item("nautilus_berry");}
nautilus_shop_state Game::shop() const {
    return {value(economy_.balance(player_wallet_)),value(economy_.balance(merchant_wallet_)),
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_SELL,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_seed",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_steel_tool",ECONOMY_BUY,1)).unit_price_minor,
        player_item_count("nautilus_seed"),item_count(merchant_bag_,"nautilus_berry"),item_count(merchant_bag_,"nautilus_seed"),
        (owned_gear_mask()&(1u<<NAUTILUS_GEAR_STEEL))?1u:0u,worn_[0]==NAUTILUS_GEAR_STEEL+1?1u:0u,item_count(merchant_bag_,"nautilus_steel_tool"),
        distance(actors_[0].pose.p,home_)<=config_.shop_reach?1u:0u,0};
}
void Game::trade(uint32_t action){
    if(distance(actors_[0].pose.p,home_)>config_.shop_reach){say(NAUTILUS_SHOP_FAR);return;}
    if(action==NAUTILUS_BUY_TOOL&&(owned_gear_mask()&(1u<<NAUTILUS_GEAR_STEEL))){say(NAUTILUS_TOOL_OWNED);return;}
    const auto item=action==NAUTILUS_BUY_SEED?"nautilus_seed":action==NAUTILUS_BUY_TOOL?"nautilus_steel_tool":"nautilus_berry";
    auto order=preferred_bags(item);
    if(action==NAUTILUS_SELL_BERRY)std::stable_partition(order.begin(),order.end(),[&](auto bag){return item_count(bag,item)>0;});
    for(auto bag:order){
        const auto e=economy_.trade(inventory_,next_request_++,"nautilus_shop",item,
            action==NAUTILUS_SELL_BERRY?ECONOMY_SELL:ECONOMY_BUY,1,player_wallet_,merchant_wallet_,bag,merchant_bag_);
        if(e==ECONOMY_OK){say(NAUTILUS_TRADE_DONE);return;}
        if(e!=ECONOMY_INVENTORY_REJECTED)break;
    }
    say(NAUTILUS_TRADE_REJECTED);
}
int Game::gear_index(std::string_view definition){
    const auto it=std::find(gear_names.begin(),gear_names.end(),definition);
    return it==gear_names.end()?-1:static_cast<int>(it-gear_names.begin());
}
uint32_t Game::equipment_mask() const noexcept{
    uint32_t mask=0;for(auto gear:worn_)if(gear)mask|=1u<<(gear-1);return mask;
}
uint32_t Game::owned_gear_mask() const{
    uint32_t mask=equipment_mask();
    for(auto bag:bags_)for(const auto& row:value(inventory_.get_snapshot(bag)).items){
        const int gear=gear_index(row.definition_id);if(gear>=0)mask|=1u<<gear;
    }
    return mask;
}
nautilus_error Game::equip_item(uint64_t item_id,int32_t target_slot){
    if(target_slot < -1 || target_slot >= NAUTILUS_SLOT_COUNT)return NAUTILUS_INVALID_ARGUMENT;
    if(!item_id||swing_>0)return NAUTILUS_DENIED;
    for(auto bag:bags_)for(const auto& row:value(inventory_.get_snapshot(bag)).items)if(row.id==item_id){
        const int gear=gear_index(row.definition_id);
        if(gear<0)return NAUTILUS_INVALID_ARGUMENT;
        const auto slot=gear_slots_[gear];const auto index=static_cast<size_t>(slot);
        // 拖错槽位不得自动穿到另一个槽，也不得修改背包和属性。
        if(target_slot>=0&&static_cast<int32_t>(slot)!=target_slot)return NAUTILUS_DENIED;
        const auto result=equipment_.equip_from(actors_[0].id,slot,bag,item_id);
        if(result!=eq::EquipmentError::none)return NAUTILUS_DENIED;
        worn_[index]=static_cast<uint32_t>(gear)+1;
        say(NAUTILUS_TOOL_EQUIPPED);return NAUTILUS_OK;
    }
    return NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error Game::unequip_slot(uint32_t slot,int32_t bag,uint32_t cell){
    if(slot>=worn_.size()||bag < -1||bag>=static_cast<int32_t>(bags_.size())||(bag<0&&cell!=UINT32_MAX))return NAUTILUS_INVALID_ARGUMENT;
    if(!worn_[slot]||swing_>0)return NAUTILUS_DENIED;
    if(bag>=0&&cell!=UINT32_MAX){
        if(cell>=config_.bag_slots)return NAUTILUS_INVALID_ARGUMENT;
        for(const auto& row:value(inventory_.get_snapshot(bags_[bag])).items)if(row.slot_index==cell){
            // 目标已占用时只允许同槽兼容装备交换，绝不覆盖物品。
            return equip_item(row.id,static_cast<int32_t>(slot));
        }
    }
    for(size_t i=0;i<bags_.size();++i){
        if(bag>=0&&i!=static_cast<size_t>(bag))continue;
        if(equipment_.unequip_to(actors_[0].id,static_cast<eq::Slot>(slot),bags_[i],cell)==eq::EquipmentError::none){
            worn_[slot]=0;return NAUTILUS_OK;
        }
    }
    return NAUTILUS_DENIED;
}
nautilus_error Game::move_item(uint64_t id,uint32_t bag,uint32_t cell){
    if(!id||bag>=bags_.size()||(cell!=UINT32_MAX&&cell>=config_.bag_slots))return NAUTILUS_INVALID_ARGUMENT;
    for(auto from:bags_)for(const auto& row:value(inventory_.get_snapshot(from)).items)if(row.id==id)
        return inventory_.move_item(from,id,bags_[bag],cell)==inv::InventoryError::none?NAUTILUS_OK:NAUTILUS_DENIED;
    return NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error Game::rename_bag(uint32_t bag,std::string_view name){
    if(bag>=bags_.size()||name.empty()||name.size()>=NAUTILUS_BAG_NAME_BYTES||
        std::all_of(name.begin(),name.end(),[](unsigned char c){return c==' ';})||
        std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))return NAUTILUS_INVALID_ARGUMENT;
    bag_names_[bag]=name;return NAUTILUS_OK;
}
bool Game::equip_definition(uint32_t gear){
    if(gear>=gear_names.size())return false;
    if(worn_[static_cast<size_t>(gear_slots_[gear])]==gear+1)return true;
    for(auto bag:bags_)for(const auto& row:value(inventory_.get_snapshot(bag)).items)
        if(row.definition_id==gear_names[gear])return equip_item(row.id)==NAUTILUS_OK;
    return false;
}
void Game::equip_tool(bool steel){
    // 快捷装备命令与背包装备接口一致：攻击中禁止换武器，避免动画与伤害不匹配。
    if(swing_>0){say(NAUTILUS_TRADE_REJECTED);return;}
    if(!equip_definition(steel?NAUTILUS_GEAR_STEEL:NAUTILUS_GEAR_TOOL))say(NAUTILUS_TRADE_REJECTED);
    else say(NAUTILUS_TOOL_EQUIPPED);
}
bool Game::restore_bags(const PlayerData& player){
    constexpr uint32_t all=(1u<<NAUTILUS_GEAR_COUNT)-1;
    if(player.gear_equipped&~all)return false;
    std::array<bool,NAUTILUS_SLOT_COUNT> occupied{};
    for(uint32_t i=0;i<gear_names.size();++i)if(player.gear_equipped&(1u<<i)){
        const auto slot=static_cast<size_t>(gear_slots_[i]);if(occupied[slot])return false;occupied[slot]=true;
    }
    if(!player.bag_names.empty()){
        if(player.bag_names.size()!=bags_.size())return false;
        for(uint32_t i=0;i<bags_.size();++i)if(rename_bag(i,player.bag_names[i])!=NAUTILUS_OK)return false;
    }
    // 候选 Game 的默认装备先清空，再恢复穿戴；最后按确切格号恢复背包。
    for(uint32_t slot=0;slot<worn_.size();++slot)if(worn_[slot]&&unequip_slot(slot)!=NAUTILUS_OK)return false;
    for(auto bag:bags_)for(const auto& row:value(inventory_.get_snapshot(bag)).items)
        if(inventory_.remove(bag,row.id,row.quantity)!=inv::InventoryError::none)return false;
    for(uint32_t i=0;i<gear_names.size();++i)if(player.gear_equipped&(1u<<i)){
        if(add_player(gear_names[i],1)!=inv::InventoryError::none||!equip_definition(i))return false;
    }
    auto owned=player.gear_equipped;
    for(const auto& row:player.stacks){
        if(row.bag_index>=bags_.size())return false;
        const int gear=gear_index(row.definition_id);
        if(gear>=0){if(owned&(1u<<gear)||row.quantity!=1)return false;owned|=1u<<gear;}
        if(inventory_.add_at(bags_[row.bag_index],row.definition_id,row.quantity,row.slot_index)!=inv::InventoryError::none)return false;
    }
    return true;
}
void Game::say(uint32_t message){
    message_=message;
    if(events_.size()==128)events_.pop_front();
    events_.push_back({tick_,message,0});
}
float Game::roll(){return std::min(std::generate_canonical<float,24>(rng_),std::nextafter(1.f,0.f));}
void Game::interact(){
    const auto& player=actors_[0];const auto& rabbit=actors_[1];
    if(rabbit.mode!=NAUTILUS_REST&&distance(player.pose.p,rabbit.pose.p)<config_.reach&&berries()){
        if(take_berry()){friendship_=std::min(friendship_+1,max_friendship);say(NAUTILUS_FED);}return;
    }
    auto it=std::find_if(bushes_.begin(),bushes_.end(),[&](const auto& b){return b.ready==0&&distance(player.pose.p,b.p)<config_.reach;});
    if(it==bushes_.end()){say(NAUTILUS_NO_FRUIT);return;}
    if(!add_berry()){say(NAUTILUS_BAG_FULL);return;}
    it->ready=config_.regrow;collection_mask_|=NAUTILUS_FOUND_BERRY;say(NAUTILUS_COLLECTED);
}
void Game::plant(){
    if(!berries()&&!player_item_count("nautilus_seed")){say(NAUTILUS_NEED_BERRY);return;}
    const auto p=actors_[0].pose.p;
    const bool near_building=std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return distance(p,b.p)<building_radius(b.kind)+.55;});
    if(water_at(p)||near_building||std::any_of(bushes_.begin(),bushes_.end(),[&](const auto& b){return distance(p,b.p)<1.3;})){say(NAUTILUS_TOO_CLOSE);return;}
    if(bushes_.size()>=max_bushes){say(NAUTILUS_GARDEN_FULL);return;}
    // 先预留内存再消耗物品，失败不会丢失浆果。
    bushes_.reserve(bushes_.size()+1);
    if(take_item("nautilus_seed")||take_berry()){bushes_.push_back({p,config_.regrow});say(NAUTILUS_PLANTED);}
}
bool Game::hit(size_t from,size_t to,const Vec3* contact){
    // Nautilus 野生生物互为中立：结算入口兜底禁止 NPC 对 NPC 造成伤害。
    if(from==to||(from!=0&&to!=0))return false;
    auto& a=actors_[from];auto& b=actors_[to];
    const auto source=value(characters_.get_snapshot(a.id)),target=value(characters_.get_snapshot(b.id));
    if(!source.alive||!target.alive)return false;
    const auto dist=distance(a.pose.p,b.pose.p);
    // 闪避无敌仅在配置的起始窗口内生效，AI 仍继续冲撞。
    if(to==0&&(height_>config_.charge_height||
        (dodge_elapsed_>=0&&dodge_elapsed_<dodge_invulnerability())))return false;
    auto attack_rule=from==0&&attack_gear_==NAUTILUS_GEAR_BOW+1?bow_rule_:rule_;
    if(from==0){attack_rule.range_m=static_cast<float>(attack_range());attack_rule.damage_multiplier*=static_cast<float>(attack_damage_scale_);}
    if(dist>attack_rule.range_m||!visible(a.pose.p,b.pose.p))return false;
    // 盾牌必须实际装备且体力足够；方向扇形先粗筛，Godot 再检测冲撞路径与盾面。
    const bool perfect_timing=to==0&&guard_held_&&!perfect_guard_used_&&guard_age_<=config_.perfect_guard_s+1e-9;
    const double block_cost=perfect_timing?config_.perfect_guard_stamina:config_.guard_stamina;
    bool blocking=to==0&&stance_==NAUTILUS_GUARD&&worn_[1]==NAUTILUS_GEAR_SHIELD+1&&
        target.stamina>=block_cost&&(dist<.001||angular(b.pose.f,toward(b.pose.p,a.pose.p))*180/std::numbers::pi<=config_.guard_half_angle_deg);
    Vec3 guard_contact{};bool guard_geometry=false;
    if(blocking&&shield_query_){
        const auto query=shield_query_(shield_user_,a.pose.p,b.pose.p,b.pose.f,height_,&guard_contact);
        require(query==0||query==1,"shield geometry provider failed");
        guard_geometry=query==1&&std::isfinite(guard_contact.x)&&std::isfinite(guard_contact.y)&&std::isfinite(guard_contact.z);
        blocking=guard_geometry;
    }
    const bool perfect=blocking&&perfect_timing;
    const auto angle=dist<.001?0.:angular(a.pose.f,toward(a.pose.p,b.pose.p))*180/std::numbers::pi;
    const auto height=from==0||to==0?height_:0.;
    co::AttackInput input{{contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,contact?1u:0u,static_cast<float>(std::hypot(dist,height)),static_cast<float>(angle),roll()},
        {source.effective_attributes.attack,roll()},
        {target.effective_attributes.defense,0,blocking?1.f:0.f,static_cast<float>(perfect?0.:config_.guard_damage_factor),0}};
    co::AttackResult result{};
    require(co::resolve_attack(attack_rule,input,result)==COMBAT_OK,"combat resolve");
    if(!result.hit)return false;
    co::EffectResult effect{};
    require(co::calculate_effect({target.health,target.effective_attributes.max_health,-result.final_damage},effect)==COMBAT_OK,"combat effect");
    const auto change=value(characters_.apply_health_delta(b.id,effect.applied_delta));
    const float damage=std::max(0.f,target.health-change.health);
    const auto direction=dist>.001?scale(toward(b.pose.p,a.pose.p),-1):toward(b.pose.p,a.pose.f);
    const Vec3* impact_point=contact?contact:(result.blocked&&guard_geometry?&guard_contact:nullptr);
    uint32_t impact_flags=(result.blocked?NAUTILUS_IMPACT_BLOCKED:0u)|
        (result.critical?NAUTILUS_IMPACT_CRITICAL:0u)|(change.died?NAUTILUS_IMPACT_KILLED:0u)|
        (from==0&&attack_heavy_?NAUTILUS_IMPACT_HEAVY:0u)|(from==0&&attack_counter_?NAUTILUS_IMPACT_COUNTER:0u)|
        (impact_point?NAUTILUS_IMPACT_CONTACT:0u)|(result.blocked&&perfect?NAUTILUS_IMPACT_PERFECT_GUARD:0u);
    if(to==0&&result.blocked&&!change.died){
        spend_stamina(block_cost);
        if(perfect){
            // 完美格挡不扣血，打断冲撞者，且每次举盾仅能触发一次。
            perfect_guard_used_=true;guard_stun_=0;counter_left_=config_.perfect_counter_window_s;
            a.mode=NAUTILUS_STUNNED;a.timer=config_.perfect_guard_stun_s;
        }else{guard_stun_=config_.guard_stun_s;counter_left_=config_.counter_window_s;}
    }
    // 玩家有效攻击可以施加动物硬直/击退；格挡、零伤害和死亡不施加。
    if(from==0&&to!=0&&damage>0&&!result.blocked&&!change.died)
        b.poise_damage+=attack_impact_scale_;
    const double poise=(b.kind==NAUTILUS_RABBIT?config_.rabbit_poise:config_.beast_poise)*
        (b.mode==NAUTILUS_CHARGE?config_.charge_poise_scale:1.);
    if(from==0&&to!=0&&damage>0&&!result.blocked&&!change.died&&b.hit_stun_cooldown<=0&&b.poise_damage+1e-9>=poise){
        b.poise_damage=0;
        b.hit_stun=config_.hit_stun_s*attack_impact_scale_;
        b.hit_stun_cooldown=std::max(config_.hit_stun_cooldown_s,b.hit_stun);
        b.push_remaining_m=config_.knockback_m*attack_impact_scale_;
        b.push_remaining_s=config_.knockback_s*attack_impact_scale_;b.push_direction=direction;
        impact_flags|=NAUTILUS_IMPACT_STAGGER;
    }
    // 在死亡重生或位移之前捕获命中地点和实例 ID；表现端只消费一次，不参与伤害计算。
    if(impacts_.size()>=256)impacts_.pop_front();
    impacts_.push_back({next_impact_id_++,universe_tick_,a.id,b.id,b.pose.p,direction,impact_point?*impact_point:Vec3{},damage,
        impact_flags,a.kind,b.kind,from==0?attack_gear_:0u});
    if(change.died){
        if(to==0){respawn(0);say(NAUTILUS_RESPAWN);}
        else{
            // 死亡位置保留到重生，不再瞬移回巢；死亡不继续执行硬直位移。
            b.hit_stun=b.push_remaining_m=b.push_remaining_s=0;
            b.mode=NAUTILUS_REST;b.timer=config_.rest;say(NAUTILUS_ANIMAL_REST);
        }
    }else if(to==0)say(result.blocked?NAUTILUS_BLOCKED:NAUTILUS_HURT);
    else if(b.kind==NAUTILUS_RABBIT){
        b.pose.f=scale(toward(b.pose.p,a.pose.p),-1);b.mode=NAUTILUS_FLEE;b.timer=1.2;say(NAUTILUS_RABBIT_FLEE);
    }else if((impact_flags&NAUTILUS_IMPACT_STAGGER)||b.mode==NAUTILUS_IDLE){
        // 硬直冷却内的轻击不会重新开始已在执行的反击前摇或冲撞。
        prepare(to,from);say(NAUTILUS_BEAST_WINDUP);
    }
    return true;
}
void Game::prepare(size_t beast,size_t target){
    // 壳角兽仅对玩家反击，不向其他野生生物进入战斗前摇。
    if(beast==0||target!=0||actors_[beast].kind!=NAUTILUS_BEAST)return;
    auto& a=actors_[beast];const auto& b=actors_[target];
    if(distance(a.pose.p,b.pose.p)>.001)a.pose.f=toward(a.pose.p,b.pose.p);
    a.target=target;a.mode=NAUTILUS_WINDUP;a.timer=config_.windup;
}
// 统一动作门禁：当前阶段、取消权限、体力与下一段定义只在业务层决策。
const AttackDefinition* Game::find_attack(std::string_view id) const noexcept{
    const auto it=std::find_if(attack_definitions_.begin(),attack_definitions_.end(),[&](const auto& a){return a.id==id;});
    return it==attack_definitions_.end()?nullptr:&*it;
}
const AttackDefinition* Game::entry_attack(uint32_t gear,bool heavy) const noexcept{
    const auto it=std::find_if(attack_definitions_.begin(),attack_definitions_.end(),[&](const auto& a){return a.entry&&a.gear==gear&&a.heavy==heavy;});
    return it==attack_definitions_.end()?nullptr:&*it;
}
bool Game::spend_stamina(double amount){
    const auto player=value(characters_.get_snapshot(actors_[0].id));
    if(player.stamina+1e-6<amount)return false;
    if(amount>0){
        value(characters_.apply_stamina_delta(player.id,-static_cast<float>(amount)));
        stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
bool Game::can_cancel_attack(uint32_t action) const noexcept{
    if(swing_<=0)return true;
    // 取消权限使用同一份状态计算，保证公开快照与业务判断一致。
    return (attack_state().cancel_actions&action)!=0;
}
void Game::cancel_attack() noexcept{
    swing_=0;melee_step_m_=0;melee_target_.reset();gather_target_.reset();attack_hits_.clear();
    attack_definition_=nullptr;buffered_attack_.reset();combo_step_=0;
    attack_resolved_=attack_heavy_=attack_counter_=attack_landed_=false;
}
bool Game::start_attack(const AttackDefinition& definition,uint64_t locked_id,uint32_t combo_step){
    if(dodge_elapsed_>=0||guard_stun_>0||height_>0||vertical_speed_>0||
       (flags_&NAUTILUS_INPUT_SECONDARY)||definition.gear!=worn_[0])return false;
    if(!spend_stamina(definition.stamina_cost))return false;
    melee_step_m_=0;melee_target_.reset();gather_target_.reset();
    attack_definition_=&definition;combo_step_=combo_step;++attack_serial_;
    attack_gear_=definition.gear;attack_resolved_=false;attack_heavy_=definition.heavy;attack_landed_=false;attack_hits_.clear();
    attack_windup_=definition.windup_s;attack_active_=definition.active_s;attack_recovery_=definition.active_s+definition.recovery_s;
    attack_damage_scale_=definition.damage_scale;attack_impact_scale_=definition.impact_scale;
    attack_counter_=counter_left_>0&&attack_gear_!=NAUTILUS_GEAR_BOW+1;
    if(attack_counter_){attack_damage_scale_*=config_.counter_damage_scale;counter_left_=0;}
    if(attack_gear_!=NAUTILUS_GEAR_BOW+1)select_melee_target(locked_id);
    swing_=attack_windup_+attack_recovery_;say(NAUTILUS_SWING);
    return true;
}
void Game::consume_buffered_attack(){
    if(!buffered_attack_||buffered_dodge_||swing_>0)return;
    const auto next=*buffered_attack_;buffered_attack_.reset();
    const auto* definition=!next.heavy&&attack_definition_&&!attack_definition_->next_action.empty()
        ?find_attack(attack_definition_->next_action):nullptr;
    const uint32_t next_step=definition?combo_step_+1:1;
    if(!definition)definition=entry_attack(worn_[0],next.heavy);
    if(definition)start_attack(*definition,next.locked_id,next_step);
}
void Game::primary_action(uint64_t locked_id,bool heavy){
    const auto* definition=entry_attack(worn_[0],heavy);
    if(!definition||buffered_dodge_||(flags_&NAUTILUS_INPUT_SECONDARY)||guard_stun_>0||dodge_elapsed_>=0)return;
    if(swing_>0){
        // buffer_s 表示允许缓存时的最大剩余攻击时间，默认覆盖完整攻击周期。
        // 接敌冻结 swing，已缓存输入随当前动作保留；多次点击不无限排队或重复消耗体力。
        if(!buffered_attack_&&attack_definition_&&attack_definition_->buffer_s>0&&
           swing_<=attack_definition_->buffer_s+1e-9)
            buffered_attack_=BufferedAttack{locked_id,heavy};
        return;
    }
    start_attack(*definition,locked_id,1);
}
uint32_t Game::player_action_mode() const noexcept{
    if(guard_stun_>0)return NAUTILUS_PLAYER_STAGGER;
    if(dodge_elapsed_>=0)return NAUTILUS_PLAYER_DODGE;
    if(swing_>0)return NAUTILUS_PLAYER_ATTACK;
    if(height_>0||vertical_speed_>0)return NAUTILUS_PLAYER_AIRBORNE;
    if(stance_==NAUTILUS_GUARD)return NAUTILUS_PLAYER_GUARD;
    return walk_||steer_?NAUTILUS_PLAYER_MOVE:NAUTILUS_PLAYER_IDLE;
}
double Game::attack_range() const noexcept{
    if(attack_gear_==NAUTILUS_GEAR_SWORD+1)return config_.sword_range_m;
    if(attack_gear_==NAUTILUS_GEAR_AXE+1)return config_.axe_range_m;
    if(attack_gear_==NAUTILUS_GEAR_BOW+1)return config_.bow_range_m;
    return rule_.range_m;
}
double Game::approach_range() const noexcept{
    return weapon_sweep_?std::min(attack_range(),config_.sweep_approach_m):attack_range();
}
void Game::select_melee_target(uint64_t locked_id){
    const auto& pose=actors_[0].pose;
    const auto main=worn_[0];
    const bool tool=main==NAUTILUS_GEAR_TOOL+1||main==NAUTILUS_GEAR_STEEL+1||main==NAUTILUS_GEAR_AXE+1;
    if(tool&&!locked_id){
        double nearest=config_.reach;
        for(size_t i=0;i<resources_.size();++i){
            const auto& node=resources_[i];
            if(!can_gather_resource(node))continue;
            const auto d=distance(pose.p,node.p);
            if(d<=nearest){gather_target_=i;nearest=d;}
        }
        if(gather_target_)return;
    }
    // 朝向相近（同一 5° 区间）时选择距离较近的目标。
    int best_band=std::numeric_limits<int>::max();
    double best_distance=0;
    bool best_in_reach=false;
    for(size_t i=1;i<actors_.size();++i){
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST||(locked_id&&actor.id!=locked_id))continue;
        const auto d=distance(pose.p,actor.pose.p);
        const double separation=std::hypot(d,height_);
        const bool in_reach=separation<=approach_range();
        // 辅助范围内可以踏步出手，伤害仍由落刀判定。
        if(separation>config_.melee_assist_range_m||!visible(pose.p,actor.pose.p))continue;
        const auto direction=d<.001?pose.f:toward(pose.p,actor.pose.p);
        const auto angle=angular(pose.f,direction)*180/std::numbers::pi;
        const int band=static_cast<int>(angle/5);
        if(melee_target_){
            if(best_in_reach&&!in_reach)continue;
            if(in_reach==best_in_reach&&(band>best_band||(band==best_band&&d>=best_distance)))continue;
        }
        best_in_reach=in_reach;
        best_band=band;
        best_distance=d;
        melee_target_=i;
        swing_from_=pose.f;
        swing_toward_=direction;
        // 留少量落刀余量，避免球面距离的舍入误差造成边界挥空。
        melee_step_m_=!height_&&d>approach_range()?d-approach_range()+0.01:0.;
    }
}
void Game::sweep_attack(double previous_s,double elapsed_s){
    // 每个有效固定步收集近邻；锁定只控制接敌方向，不禁止刀刃横扫其他敌人。
    const auto& player=actors_[0];
    sweep_candidates_.clear();
    for(size_t i=1;i<actors_.size();++i){
        const auto& a=actors_[i];
        if(a.mode==NAUTILUS_REST||distance(player.pose.p,a.pose.p)>attack_range()||
           std::find(attack_hits_.begin(),attack_hits_.end(),a.id)!=attack_hits_.end())continue;
        sweep_candidates_.push_back({a.id,a.pose.p,a.kind});
    }
    if(sweep_candidates_.empty())return;
    sweep_contacts_.assign(sweep_candidates_.size(),{});
    nautilus_sweep_request request{player.pose.p,player.pose.f,height_,previous_s,elapsed_s,
        attack_windup_+attack_recovery_,attack_windup_,attack_active_,attack_gear_,uint32_t(attack_heavy_),{}};
    if(attack_definition_)std::copy(attack_definition_->animation.begin(),attack_definition_->animation.end(),request.animation);
    // 提供者失败时明确失败，禁止退回数值扇形造成隔空伤害。
    require(weapon_sweep_(sweep_user_,&request,sweep_candidates_.data(),uint32_t(sweep_candidates_.size()),sweep_contacts_.data())==0,"weapon sweep provider failed");
    for(size_t j=0;j<sweep_candidates_.size();++j){
        const auto& contact=sweep_contacts_[j];
        if(!contact.hit)continue;
        const auto id=sweep_candidates_[j].id;
        if(!std::isfinite(contact.point.x)||!std::isfinite(contact.point.y)||!std::isfinite(contact.point.z))continue;
        // 几何提供者只确认接触，业务再次校验存活、距离、视线并提交伤害。
        const auto found=std::find_if(actors_.begin()+1,actors_.end(),[&](const Actor& a){return a.id==id;});
        if(found==actors_.end()||found->mode==NAUTILUS_REST)continue;
        attack_hits_.push_back(id);
        if(hit(0,size_t(found-actors_.begin()),&contact.point))attack_landed_=true;
    }
}
void Game::strike(){
    if(attack_gear_!=NAUTILUS_GEAR_BOW+1){
        if(gather_target_&&can_gather_resource(resources_[*gather_target_])){
            collect_resource(resources_[*gather_target_]);
            return;
        }
        if(melee_target_&&actors_[*melee_target_].mode!=NAUTILUS_REST&&hit(0,*melee_target_))return;
        say(NAUTILUS_MISS);
        return;
    }
    std::vector<size_t> targets;
    for(size_t i=1;i<actors_.size();++i)targets.push_back(i);
    std::stable_sort(targets.begin(),targets.end(),[&](size_t a,size_t b){
        return distance(actors_[0].pose.p,actors_[a].pose.p)<distance(actors_[0].pose.p,actors_[b].pose.p);
    });
    for(auto i:targets)if(actors_[i].mode!=NAUTILUS_REST&&hit(0,i))return;
    say(NAUTILUS_MISS);
}
void Game::jump(){
    // 起跳命令代表释放空格，先取出并清空蓄力，失败时也不保留旧输入。
    const double charge=std::clamp(jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    jump_charge_s_=0;
    if(guard_stun_>0||dodge_elapsed_>=0||height_>0||vertical_speed_!=0||stance_==NAUTILUS_GUARD||stance_==NAUTILUS_CROUCH||
        (flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH|NAUTILUS_INPUT_JUMP_HELD)))return;
    if(buffered_dodge_||!can_cancel_attack(NAUTILUS_CANCEL_JUMP))return;
    if(swing_>0)cancel_attack();
    // 蓄力只改变起跳初速度；竖直积分继续由现有运动执行器负责。
    vertical_speed_=std::lerp(config_.jump_min_speed,config_.jump_speed,charge);
}
double Game::dodge_duration() const noexcept{
    return dodge_kind_==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
}
double Game::dodge_invulnerability() const noexcept{
    return dodge_kind_==NAUTILUS_STEP_EVADE?config_.step_dodge_invulnerable_s:config_.dodge_invulnerable_s;
}
bool Game::dodge(uint32_t kind,std::optional<Vec3> direction){
    if(flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))return false;
    // 两种闪避共用一个槽。后半段、空中、硬直或已在闪避时，等待当前动作完成。
    if(dodge_elapsed_>=0||guard_stun_>0||height_>0||vertical_speed_>0||!can_cancel_attack(NAUTILUS_CANCEL_DODGE)){
        if(!buffered_dodge_)buffered_dodge_=BufferedDodge{kind,direction};
        buffered_attack_.reset();
        return true;
    }
    const double cost=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_stamina:config_.dodge_stamina;
    if(!spend_stamina(cost))return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    cancel_attack();buffered_dodge_.reset();
    auto& player=actors_[0];
    Vec3 desired=direction?(dot(*direction,*direction)>0?*direction:scale(player.pose.f,-1)):player.pose.f;
    dodge_direction_=toward(player.pose.p,desired);
    dodge_kind_=kind;
    if(kind==NAUTILUS_DODGE_FORWARD)player.pose.f=dodge_direction_; // 翻滚朝移动方向
    dodge_elapsed_=0;
    return true;
}
double Game::dodge_progress(double elapsed) const noexcept{
    const double t=std::clamp(elapsed/dodge_duration(),0.,1.);
    // 闪身使用平滑加减速；翻滚按真实动作的累计根位移比例推进。
    if(dodge_kind_==NAUTILUS_STEP_EVADE)return t*t*(3-2*t);
    const auto& curve=config_.dodge_curve;
    const double x=t*(curve.size()-1);
    const size_t i=static_cast<size_t>(x);
    if(i+1>=curve.size())return curve.back();
    return std::lerp(curve[i],curve[i+1],x-i);
}
void Game::step(double dt){
    ++tick_;set_time(universe_tick_+1);
    guard_stun_=std::max(0.,guard_stun_-dt);counter_left_=std::max(0.,counter_left_-dt);
    stamina_regen_delay_=std::max(0.,stamina_regen_delay_-dt);
    if(dodge_elapsed_>=dodge_duration()-1e-9)dodge_elapsed_=-1;
    // 一次动作只保存一个后续闪避；已缓存时，本固定步新增的重复闪避全部丢弃。
    const auto is_evade=[](const Action& a){return a.kind==NAUTILUS_DODGE_FORWARD||a.kind==NAUTILUS_STEP_EVADE;};
    const auto evade=std::find_if(actions_.begin(),actions_.end(),is_evade);
    std::optional<BufferedDodge> incoming;
    if(evade!=actions_.end())incoming=BufferedDodge{evade->kind,evade->dodge_direction};
    std::erase_if(actions_,is_evade);
    const bool guarding=(flags_&NAUTILUS_INPUT_SECONDARY)!=0;
    if(flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))buffered_dodge_.reset();
    if(buffered_dodge_){
        if(dodge_elapsed_<0&&swing_<=0&&height_<=0&&vertical_speed_==0&&guard_stun_<=0){
            const auto next=*buffered_dodge_;buffered_dodge_.reset();dodge(next.kind,next.direction);
        }
    }else if(incoming)dodge(incoming->kind,incoming->direction);
    // 缓存闪避优先于攻击缓冲，且在后半段等待自然完成，不被普通移动/格挡抢占。
    if(guarding&&swing_>0&&!buffered_dodge_&&can_cancel_attack(NAUTILUS_CANCEL_GUARD)&&!height_&&dodge_elapsed_<0)cancel_attack();
    if(buffered_attack_){
        if(guarding||buffered_dodge_)buffered_attack_.reset();
        else if(swing_<=0)consume_buffered_attack();
    }
    // 本固定步有待处理动作时先不恢复体力，避免攻击开始帧既恢复又扣除。
    if(actions_.empty()&&swing_<=0&&!buffered_attack_&&!guarding&&dodge_elapsed_<0&&
        !(walk_&&(flags_&NAUTILUS_INPUT_SPRINT))&&stamina_regen_delay_<=0){
        const auto player=value(characters_.get_snapshot(actors_[0].id));
        if(player.stamina<player.effective_attributes.max_stamina)
            value(characters_.apply_stamina_delta(player.id,static_cast<float>(config_.stamina_regen_mps*dt)));
    }
    while(!actions_.empty()){
        const auto action=actions_.front();actions_.pop_front();
        switch(action.kind){case NAUTILUS_INTERACT:interact();break;case NAUTILUS_PLANT:plant();break;
            case NAUTILUS_PRIMARY_ACTION:primary_action(action.locked_id);break;
            case NAUTILUS_HEAVY_ATTACK:primary_action(action.locked_id,true);break;
            case NAUTILUS_JUMP:jump();break;
            case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:trade(action.kind);break;
            case NAUTILUS_EQUIP_TOOL:equip_tool();break;
            case NAUTILUS_EQUIP_BASIC_TOOL:equip_tool(false);break;
            case NAUTILUS_GATHER_WOOD:gather(NAUTILUS_WOOD);break;
            case NAUTILUS_GATHER_STONE:gather(NAUTILUS_STONE);break;
            case NAUTILUS_CRAFT_BENCH:craft(NAUTILUS_BENCH);break;
            case NAUTILUS_CRAFT_CABIN:craft(NAUTILUS_CABIN);break;
            case NAUTILUS_PLACE_BENCH:place_building(NAUTILUS_BENCH);break;
            case NAUTILUS_PLACE_CABIN:place_building(NAUTILUS_CABIN);break;
            case NAUTILUS_REMOVE_BUILDING:remove_building();break;
            default:break;}
    }
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    if((flags_&NAUTILUS_INPUT_JUMP_HELD)&&height_<=0&&vertical_speed_==0&&dodge_elapsed_<0&&guard_stun_<=0&&
        !buffered_dodge_&&!(flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))&&can_cancel_attack(NAUTILUS_CANCEL_JUMP))
        jump_charge_s_=std::min(config_.jump_hold_max_s,jump_charge_s_+dt);
    else jump_charge_s_=0;
    // 有缓冲的连击优先于普通移动取消，避免按方向键时丢掉下一段。
    if(walk_&&swing_>0&&!buffered_attack_&&!buffered_dodge_&&can_cancel_attack(NAUTILUS_CANCEL_MOVE))cancel_attack();
    refresh_obstacles(); // 动态建筑变化在本固定步生效。
    const auto& c=config_;auto& player=actors_[0];
    if(vertical_speed_||height_){
        const double gravity=c.gravity; // 起跳后不再根据按键改变重力或上升速度。
        if(vertical_motion_){
            double actual[2]{};
            require(vertical_motion_(motion_user_,height_,vertical_speed_,gravity,dt,actual)==0&&
                std::isfinite(actual[0])&&std::isfinite(actual[1])&&actual[0]>=0&&
                (actual[0]>0||actual[1]==0),"invalid motion feedback");
            height_=actual[0];vertical_speed_=actual[1];
        }else{
            height_=std::max(0.,height_+vertical_speed_*dt-.5*gravity*dt*dt);
            vertical_speed_=height_>0?vertical_speed_-gravity*dt:0;
        }
    }
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.movement_speed_mps;
    stance_=NAUTILUS_WALK;
    if(!height_&&(flags_&NAUTILUS_INPUT_SECONDARY)&&!swing_){stance_=NAUTILUS_GUARD;speed=c.crouch_speed;}
    else if(!height_&&(flags_&NAUTILUS_INPUT_CROUCH)){stance_=NAUTILUS_CROUCH;speed=c.crouch_speed;}
    else if((flags_&NAUTILUS_INPUT_SPRINT)&&walk_>0&&!swing_&&dodge_elapsed_<0&&guard_stun_<=0&&
        spend_stamina(c.sprint_stamina_per_s*dt)){stance_=NAUTILUS_SPRINT;speed=c.sprint_speed;}
    // 完美格挡计时从实际进入防御姿态开始，而不是从按键被阻塞时开始。
    if(stance_==NAUTILUS_GUARD&&dodge_elapsed_<0){
        if(!guard_held_){guard_held_=true;guard_age_=0;perfect_guard_used_=false;}
        else guard_age_+=dt;
    }else{guard_held_=false;guard_age_=0;perfect_guard_used_=false;}
    // 水域可涉水通行，但速度减半；建筑和种植仍需陆地。
    if(water_at(player.pose.p))speed*=.5;
    if(guard_stun_>0){
        walk_forward_.reset();
    }else if(dodge_elapsed_>=0){
        walk_forward_.reset();
        const bool step_dodge=dodge_kind_==NAUTILUS_STEP_EVADE;
        stance_=step_dodge?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE;
        const double duration=dodge_duration();
        const double next=dodge_elapsed_+dt>=duration-1e-9?duration:dodge_elapsed_+dt;
        // 权威位移以米计算；碰撞阻挡不补偿，闪身保持身体朝向、翻滚朝移动方向。
        const double distance_m=step_dodge?c.step_dodge_distance_m:c.dodge_distance_m;
        const double delta=distance_m*(dodge_progress(next)-dodge_progress(dodge_elapsed_));
        const auto face=player.pose.f;
        Pose travel{player.pose.p,toward(player.pose.p,dodge_direction_)};
        move_pose(travel,delta*(water_at(player.pose.p)?.5:1.),false);
        player.pose=travel;dodge_direction_=travel.f;
        if(step_dodge)player.pose.f=toward(travel.p,face);
        dodge_elapsed_=next;
    }else if(swing_>0&&melee_step_m_<=0){
        // 挥击动画双脚着地，收招后恢复方向输入。
        walk_forward_.reset();
    }else if(movement_){
        if(walk_){
            Pose travel{player.pose.p,toward(player.pose.p,*movement_)};
            move_pose(travel,speed*dt,false,true);
            player.pose=travel;
        }
        if(dot(facing_,facing_)>0)player.pose.f=toward(player.pose.p,facing_);
    }else if(walk_){
        // 持续行走时保留输入基准，避免每个固定步都在上一次斜向上再转 45 度。
        Pose movement{player.pose.p,walk_forward_.value_or(player.pose.f)};
        const double offset=walk_*steer_*std::numbers::pi/4;
        if(steer_)turn(movement,offset);
        const auto requested_facing=movement.f;
        move_pose(movement,walk_*speed*dt,false,true);
        player.pose=movement;
        // 身体朝向保持输入意图的切向投影，不因侧滑实际速度而突然旋转。
        player.pose.f=toward(movement.p,requested_facing);
        movement.f=player.pose.f;
        if(steer_)turn(movement,-offset);
        walk_forward_=movement.f;
    }else{
        walk_forward_.reset();
        if(steer_)turn(player.pose,steer_*c.turn_speed*dt);
    }
    bool approaching=false;
    if(melee_step_m_>0&&melee_target_&&swing_>0){
        const auto& target=actors_[*melee_target_];
        const double gap=distance(player.pose.p,target.pose.p)-approach_range();
        if(!walk_&&!height_&&gap>0&&target.mode!=NAUTILUS_REST&&visible(player.pose.p,target.pose.p)){
            // 接敌使用行走速度与行走动画；受阻或走完本次步长后开始挥击。
            const double step=std::min({speed*dt,gap+0.01,melee_step_m_});
            player.pose.f=toward(player.pose.p,target.pose.p);
            if(step>0&&move_pose(player.pose,step,false)){
                melee_step_m_=std::max(0.,melee_step_m_-step);
                swing_from_=player.pose.f;
                swing_toward_=player.pose.f;
                approaching=true;
            }
        }
        if(!approaching){
            melee_step_m_=0;
            swing_from_=player.pose.f;
            if(distance(player.pose.p,target.pose.p)>.001)
                swing_toward_=toward(player.pose.p,target.pose.p);
        }
    }
    const auto before=swing_;
    if(!approaching)swing_=std::max(0.,before-dt);
    if(!approaching&&before>attack_recovery_&&melee_target_){
        // 按前摇进度转向出手时的方向，目标仍能在落刀前闪开。
        const double t=std::clamp(1-(swing_-attack_recovery_)/attack_windup_,0.,1.);
        Pose aim{player.pose.p,toward(player.pose.p,swing_from_)};
        const auto dest=toward(aim.p,swing_toward_);
        Pose right=aim;
        turn(right,std::numbers::pi/2);
        turn(aim,t*std::atan2(dot(right.f,dest),dot(aim.f,dest)));
        player.pose.f=aim.f;
    }
    if(!approaching&&before>0&&swing_<=attack_recovery_+1e-9){
        // 采集、弓与无引擎参考实现仍单次结算；Godot 近战在有效窗口连续扫掠。
        if(weapon_sweep_&&attack_gear_!=NAUTILUS_GEAR_BOW+1&&!gather_target_){
            const double duration=attack_windup_+attack_recovery_;
            const double end=attack_windup_+attack_active_;
            const double previous=duration-before,elapsed=duration-swing_;
            if(previous<end-1e-9&&elapsed>=attack_windup_-1e-9)
                sweep_attack(std::clamp(previous,attack_windup_,end),std::clamp(elapsed,attack_windup_,end));
            if(elapsed>=end-1e-9&&!attack_landed_&&!attack_resolved_)say(NAUTILUS_MISS);
            if(elapsed>=end-1e-9)attack_resolved_=true;
        }else if(!attack_resolved_){attack_resolved_=true;strike();}
    }
    const auto growth=environment_.plant_growth_multiplier;
    for(auto& bush:bushes_)bush.ready=std::max(0.,bush.ready-dt*growth);
    update_home(dt);
    update_ecology();
    for(size_t i=1;i<actors_.size();++i)update_animal(i,dt);
    // 在完成本固定步后开启下一段，避免快照在两段之间出现一帧待机。
    if(swing_<=1e-9){swing_=0;consume_buffered_attack();}
}
void Game::update_animal(size_t index,double dt){
    auto& a=actors_[index];const auto& c=config_;
    a.hit_stun_cooldown=std::max(0.,a.hit_stun_cooldown-dt);
    a.poise_damage=std::max(0.,a.poise_damage-c.poise_recovery_per_s*dt);
    if(a.hit_stun>1e-9&&a.mode!=NAUTILUS_REST){
        // 受力方向保持在球面切平面；每步由已注册的 Motion Provider 执行碰撞。
        if(a.push_remaining_s>1e-9&&a.push_remaining_m>1e-9){
            const double slice=std::min(dt,a.push_remaining_s);
            const double step=a.push_remaining_m*slice/a.push_remaining_s;
            const auto facing=a.pose.f;
            Pose push{a.pose.p,toward(a.pose.p,a.push_direction)};
            move_pose(push,step,false);
            a.pose.p=push.p;a.pose.f=toward(push.p,facing);
            a.push_direction=push.f;
            a.push_remaining_m=std::max(0.,a.push_remaining_m-step);
            a.push_remaining_s=std::max(0.,a.push_remaining_s-slice);
        }
        a.hit_stun=std::max(0.,a.hit_stun-dt);
        return; // 不推进原 AI 前摇、冲撞或逃跑计时
    }
    a.timer=std::max(0.,a.timer-dt);
    if(a.mode==NAUTILUS_IDLE){
        const auto angle_to=[&](Vec3 p){
            return static_cast<float>(distance(a.pose.p,p)<.001?0:angular(a.pose.f,toward(a.pose.p,p))*180/std::numbers::pi);
        };
        const auto perceive=[&](Vec3 p,double range){
            if(distance(a.pose.p,p)>range)return 0u;
            uint32_t flags=visible(a.pose.p,p)?AI_VISIBLE:0u;
            if((flags&AI_VISIBLE)&&can_approach(a.pose.p,p))flags|=AI_REACHABLE;
            return flags;
        };
        auto goal=index<4?actors_[2].nest.p:a.nest.p; // 新增原住生物在各自出生区活动
        if(a.kind==NAUTILUS_RABBIT){
            // 业务提供球面距离及可用性；通用 AI 只负责筛选和评分。
            goal=a.nest.p;
            std::vector<ai::Candidate> candidates;
            candidates.reserve(bushes_.size());
            for(size_t k=0;k<bushes_.size();++k){
                const auto& bush=bushes_[k];
                candidates.push_back({uint64_t(k+1),static_cast<float>(distance(a.pose.p,bush.p)),angle_to(bush.p),0,0,
                    bush.ready==0&&(index==1||distance(a.nest.p,bush.p)<12)?perceive(bush.p,forage_rule_.radius_m):0u,0});
            }
            ai::TargetResult food{};
            require(ai::select_target(forage_rule_,candidates,food)==AI_OK,"AI forage");
            const auto player_distance=distance(a.pose.p,actors_[0].pose.p);
            const ai::Candidate friend_candidate{actors_[0].id,static_cast<float>(player_distance),angle_to(actors_[0].pose.p),0,0,
                index==1&&friendship_?(perceive(actors_[0].pose.p,follow_rule_.radius_m)|AI_ALIVE):0u,0};
            ai::TargetResult follow{};
            require(ai::select_target(follow_rule_,std::span<const ai::Candidate>(&friend_candidate,1),follow)==AI_OK,"AI follow");
            // 业务自定义行为编号和优先级，不把兔子规则写入通用库。
            const std::array<ai::ActionOption,3> options{{{0,1,0,0},{1,food.id?1u:0u,1,0},{2,follow.id?1u:0u,2,0}}};
            uint32_t action=0;
            require(ai::choose_action(options,action)==AI_OK,"AI choose rabbit action");
            if(action==1)goal=bushes_[food.index].p;
            else if(action==2)goal=actors_[0].pose.p;
        }
        // 夜晚或恶劣天气回巢休息，战斗中的动物不强制打断。
        const bool night=environment_.state.day_fraction<.22||environment_.state.day_fraction>.78||environment_.animals_hide;
        if(night)goal=a.nest.p;
        if(distance(a.pose.p,goal)>1){
            a.pose.f=toward(a.pose.p,goal);
            move_pose(a.pose,dt*value(characters_.get_snapshot(a.id)).effective_attributes.movement_speed_mps,true);
        }
        // 野怪不主动选敌，保留觅食、跟随、归巢和受到玩家攻击后的反击。
        return;
    }
    // 防御性校验：任何非玩家目标都不能触发野怪冲撞。
    if((a.mode==NAUTILUS_WINDUP||a.mode==NAUTILUS_CHARGE)&&a.target!=0){
        a.mode=NAUTILUS_IDLE;a.timer=0;return;
    }
    if(a.mode==NAUTILUS_WINDUP&&!a.timer){a.mode=NAUTILUS_CHARGE;a.timer=.8;}
    if(a.mode==NAUTILUS_CHARGE){
        if(actors_[a.target].mode!=NAUTILUS_REST&&distance(a.pose.p,actors_[a.target].pose.p)<1.35&&hit(index,a.target)){
            // 完美格挡已经将攻击者设为眩晕，不得被普通收招覆盖。
            if(a.mode!=NAUTILUS_STUNNED){a.mode=NAUTILUS_RECOVER;a.timer=1;}return;
        }
        if(!move_pose(a.pose,dt*c.charge_speed,false)){a.mode=NAUTILUS_STUNNED;a.timer=2;return;}
    }
    if(a.mode==NAUTILUS_FLEE)move_pose(a.pose,dt*3,true);
    if(!a.timer){if(a.mode==NAUTILUS_REST)respawn(index);a.mode=NAUTILUS_IDLE;}
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    if(walk<-1||walk>1||steer<-1||steer>1||flags>15||(action>NAUTILUS_DODGE_FORWARD&&action!=NAUTILUS_HEAVY_ATTACK&&action!=NAUTILUS_STEP_EVADE))return NAUTILUS_INVALID_ARGUMENT;
    if(action&&actions_.size()>=64)return NAUTILUS_QUEUE_FULL;
    if(action)actions_.push_back({action,locked_id});
    movement_.reset();
    walk_=walk;steer_=steer;flags_=flags;return NAUTILUS_OK;
}
void Game::set_motion(Vec3 movement,Vec3 facing,uint32_t action){
    movement_=movement;facing_=facing;
    if((action==NAUTILUS_DODGE_FORWARD||action==NAUTILUS_STEP_EVADE)&&!actions_.empty()&&actions_.back().kind==action)
        actions_.back().dodge_direction=movement;
}
uint32_t Game::update(double elapsed_ms){
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step(.02);
    return steps;
}
void Game::pause(){
    clock_.reset();actions_.clear();buffered_attack_.reset();buffered_dodge_.reset();walk_=steer_=0;walk_forward_.reset();movement_.reset();
    flags_=0;dodge_elapsed_=-1;guard_held_=perfect_guard_used_=false;guard_age_=0;jump_charge_s_=0;
    if(stance_==NAUTILUS_DODGE||stance_==NAUTILUS_STEP_DODGE||stance_==NAUTILUS_GUARD)stance_=NAUTILUS_WALK;
}
GameSnapshot Game::snapshot() const {
    GameSnapshot result{};
    static_cast<nautilus_snapshot&>(result)=snapshot_header();
    result.actors.resize(result.actor_count);
    read_actors(result.actors);
    return result;
}
void Game::read_actors(std::span<nautilus_actor> out) const {
    for(size_t i=0;i<actors_.size();++i){
        const auto& a=actors_[i];const auto s=value(characters_.get_snapshot(a.id));
        out[i]={a.pose.p,a.pose.f,a.id,s.health,s.effective_attributes.max_health,s.effective_attributes.attack,a.kind,a.mode,0};
    }
}
nautilus_snapshot Game::snapshot_header() const {
    nautilus_snapshot out{};
    out.actor_count=static_cast<uint32_t>(actors_.size());out.equipment_mask=equipment_mask();
    out.rock=rock_;out.home=home_;out.radius=config_.radius;out.height=height_;out.swing=melee_step_m_>0?0.:swing_;
    const auto* idle=entry_attack(worn_[0],false);
    out.swing_duration=swing_>0?attack_windup_+attack_recovery_:
        (idle?idle->windup_s+idle->active_s+idle->recovery_s:1.);
    out.dodge_phase=dodge_elapsed_<0?-1.:std::clamp(dodge_elapsed_/dodge_duration(),0.,1.);
    out.tick=tick_;out.friendship=friendship_;out.berries=berries();out.stance=stance_;out.message=message_;out.bush_count=static_cast<uint32_t>(bushes_.size());
    return out;
}
nautilus_attack_state Game::attack_state() const noexcept{
    nautilus_attack_state state{};
    state.player_action=player_action_mode();state.counter_left_s=counter_left_;state.guard_age_s=guard_age_;
    state.buffered=buffered_attack_.has_value();state.dodge_buffered=buffered_dodge_.has_value();
    if(swing_<=0||!attack_definition_)return state;
    state.serial=attack_serial_;state.combo_step=combo_step_;
    std::copy(attack_definition_->id.begin(),attack_definition_->id.end(),state.action_id);
    std::copy(attack_definition_->animation.begin(),attack_definition_->animation.end(),state.animation);
    state.duration_s=attack_windup_+attack_recovery_;state.windup_s=attack_windup_;
    state.active_s=attack_active_;state.gear=attack_gear_;state.heavy=attack_heavy_;state.counter=attack_counter_;
    state.elapsed_s=std::clamp(state.duration_s-swing_,0.,state.duration_s);
    if(melee_step_m_>0)state.stage=NAUTILUS_ATTACK_APPROACH;
    else if(state.elapsed_s<state.windup_s-1e-9)state.stage=NAUTILUS_ATTACK_WINDUP;
    else if(state.elapsed_s<state.windup_s+state.active_s-1e-9)state.stage=NAUTILUS_ATTACK_ACTIVE;
    else state.stage=NAUTILUS_ATTACK_RECOVERY;
    if((state.stage==NAUTILUS_ATTACK_APPROACH||state.stage==NAUTILUS_ATTACK_WINDUP)&&attack_definition_->cancel_windup)
        state.cancel_actions=attack_definition_->cancel_actions&(NAUTILUS_CANCEL_DODGE|NAUTILUS_CANCEL_GUARD);
    else if(state.stage==NAUTILUS_ATTACK_RECOVERY&&swing_<=attack_definition_->cancel_recovery_s+1e-9)
        state.cancel_actions=attack_definition_->cancel_actions;
    // 闪避独立于其他取消窗口：达到阈值后（包括恰好 50%）必须等待自然结束。
    state.cancel_actions&=~uint32_t(NAUTILUS_CANCEL_DODGE);
    if(state.stage==NAUTILUS_ATTACK_APPROACH||
       state.elapsed_s+1e-9<state.duration_s*config_.attack_dodge_cancel_phase)
        state.cancel_actions|=attack_definition_->cancel_actions&NAUTILUS_CANCEL_DODGE;
    return state;
}
uint32_t Game::read_impacts(std::span<nautilus_impact> out){
    uint32_t written=0;
    while(written<out.size()&&!impacts_.empty()){out[written++]=impacts_.front();impacts_.pop_front();}
    return written;
}
uint32_t Game::read_events(std::span<nautilus_event> out){
    uint32_t written=0;while(written<out.size()&&!events_.empty()){out[written++]=events_.front();events_.pop_front();}return written;
}
}
