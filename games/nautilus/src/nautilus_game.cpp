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
    :config_(load_config(root/"world.yaml")),planet_(root,style,seed),rng_(seed),player_id_(player_id),planet_id_(planet_id),climate_(load_planet_climate(root,style)){
    set_time(0);
    require(player_id_&&planet_id_,"world identity");
    for(auto kind:kinds) {
        auto d=value(ch::load_template(root/"templates/character"/(std::string(kind)+".yaml")));
        require(characters_.register_template(std::move(d))==ch::CharacterError::none,"character template");
    }
    for(auto name:{"berry","tool","seed","steel_tool","wood","stone","bench","cabin"}) {
        auto d=value(inv::load_template(root/"templates/inventory"/(std::string(name)+".yaml")));
        require(inventory_.register_template(std::move(d))==inv::InventoryError::none,"item template");
    }
    require(equipment_.register_template(value(eq::load_template(root/"templates/equipment/tool.yaml")))==eq::EquipmentError::none,"equipment template");
    require(equipment_.register_template(value(eq::load_template(root/"templates/equipment/steel_tool.yaml")))==eq::EquipmentError::none,"steel tool template");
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
    forage_rule_=value(ai::load_template(root/"templates/ai/forage.yaml")).rule;
    follow_rule_=value(ai::load_template(root/"templates/ai/follow.yaml")).rule;
    rival_rule_=value(ai::load_template(root/"templates/ai/rival.yaml")).rule;
    bag_=value(inventory_.create(config_.bag_slots,config_.bag_weight_g));
    tool_bag_=value(inventory_.create(2,config_.tool_bag_weight_g));
    require(inventory_.add(tool_bag_,"nautilus_tool",1)==inv::InventoryError::none,"create tool");
    tool_=value(inventory_.get_snapshot(tool_bag_)).items.at(0).id;
    actors_[0].id=create_actor(NAUTILUS_PLAYER);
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
        if(count)require(inventory_.add(bag_,name,count)==inv::InventoryError::none,"starter inventory capacity");
    if(config_.starter_steel_tool)
        require(inventory_.add(tool_bag_,"nautilus_steel_tool",1)==inv::InventoryError::none,"starter tool capacity");
}

uint64_t Game::create_actor(uint32_t kind){
    auto id=value(characters_.create(std::string("nautilus_")+kinds[kind]));
    if(kind==NAUTILUS_PLAYER){
        require(equipment_.attach(id,tool_bag_)==eq::EquipmentError::none,"attach tool bag");
        require(equipment_.equip(id,eq::Slot::main_hand,tool_)==eq::EquipmentError::none,"equip tool");
    }
    return id;
}
void Game::respawn(size_t index){
    auto& a=actors_[index];
    // 完整会话拥有各模块；死亡实例不复活，工具仍保留原物品 ID。
    if(index==0){
        require(equipment_.unequip(a.id,eq::Slot::main_hand)==eq::EquipmentError::none,"unequip tool");
        require(equipment_.detach(a.id)==eq::EquipmentError::none,"detach tool bag");
    }
    require(characters_.destroy(a.id)==ch::CharacterError::none,"destroy actor");
    a.id=create_actor(a.kind);a.pose=a.nest;a.mode=NAUTILUS_IDLE;a.timer=0;
    if(index==0){swing_=height_=vertical_speed_=0;stance_=NAUTILUS_WALK;}
}
uint32_t Game::item_count(uint64_t bag,std::string_view definition) const {
    uint64_t total=0;
    for(const auto& item:value(inventory_.get_snapshot(bag)).items)if(item.definition_id==definition)total+=item.quantity;
    require(total<=std::numeric_limits<uint32_t>::max(),"item count overflow");return static_cast<uint32_t>(total);
}
uint32_t Game::berries() const{return item_count(bag_,"nautilus_berry");}
bool Game::add_berry(uint32_t quantity){return inventory_.add(bag_,"nautilus_berry",quantity)==inv::InventoryError::none;}
bool Game::take_item(uint64_t bag,std::string_view definition){
    const auto snapshot=value(inventory_.get_snapshot(bag));
    for(const auto& item:snapshot.items)if(item.definition_id==definition){
        require(inventory_.remove(bag,item.id,1)==inv::InventoryError::none,"consume item");return true;
    }
    return false;
}
bool Game::take_berry(){return take_item(bag_,"nautilus_berry");}
nautilus_shop_state Game::shop() const {
    return {value(economy_.balance(player_wallet_)),value(economy_.balance(merchant_wallet_)),
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_SELL,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_seed",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_steel_tool",ECONOMY_BUY,1)).unit_price_minor,
        item_count(bag_,"nautilus_seed"),item_count(merchant_bag_,"nautilus_berry"),item_count(merchant_bag_,"nautilus_seed"),
        upgraded_||item_count(tool_bag_,"nautilus_steel_tool")?1u:0u,upgraded_?1u:0u,item_count(merchant_bag_,"nautilus_steel_tool"),
        distance(actors_[0].pose.p,home_)<=config_.shop_reach?1u:0u,0};
}
void Game::trade(uint32_t action){
    if(distance(actors_[0].pose.p,home_)>config_.shop_reach){say(NAUTILUS_SHOP_FAR);return;}
    if(action==NAUTILUS_BUY_TOOL&&(upgraded_||item_count(tool_bag_,"nautilus_steel_tool"))){say(NAUTILUS_TOOL_OWNED);return;}
    const auto item=action==NAUTILUS_BUY_SEED?"nautilus_seed":action==NAUTILUS_BUY_TOOL?"nautilus_steel_tool":"nautilus_berry";
    const auto bag=action==NAUTILUS_BUY_TOOL?tool_bag_:bag_;
    const auto e=economy_.trade(inventory_,next_request_++,"nautilus_shop",item,
        action==NAUTILUS_SELL_BERRY?ECONOMY_SELL:ECONOMY_BUY,1,player_wallet_,merchant_wallet_,bag,merchant_bag_);
    say(e==ECONOMY_OK?NAUTILUS_TRADE_DONE:NAUTILUS_TRADE_REJECTED);
}
void Game::equip_tool(bool steel){
    if(upgraded_==steel){say(NAUTILUS_TOOL_EQUIPPED);return;}
    const auto definition=steel?"nautilus_steel_tool":"nautilus_tool";
    for(const auto& item:value(inventory_.get_snapshot(tool_bag_)).items)if(item.definition_id==definition){
        require(equipment_.swap(actors_[0].id,eq::Slot::main_hand,item.id)==eq::EquipmentError::none,"equip steel tool");
        tool_=item.id;upgraded_=steel;say(NAUTILUS_TOOL_EQUIPPED);return;
    }
    say(NAUTILUS_TRADE_REJECTED);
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
    if(!berries()&&!item_count(bag_,"nautilus_seed")){say(NAUTILUS_NEED_BERRY);return;}
    const auto p=actors_[0].pose.p;
    const bool near_building=std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return distance(p,b.p)<building_radius(b.kind)+.55;});
    if(water_at(p)||near_building||std::any_of(bushes_.begin(),bushes_.end(),[&](const auto& b){return distance(p,b.p)<1.3;})){say(NAUTILUS_TOO_CLOSE);return;}
    if(bushes_.size()>=max_bushes){say(NAUTILUS_GARDEN_FULL);return;}
    // 先预留内存再消耗物品，失败不会丢失浆果。
    bushes_.reserve(bushes_.size()+1);
    if(take_item(bag_,"nautilus_seed")||take_berry()){bushes_.push_back({p,config_.regrow});say(NAUTILUS_PLANTED);}
}
bool Game::hit(size_t from,size_t to){
    auto& a=actors_[from];auto& b=actors_[to];
    const auto source=value(characters_.get_snapshot(a.id)),target=value(characters_.get_snapshot(b.id));
    if(!source.alive||!target.alive)return false;
    const auto dist=distance(a.pose.p,b.pose.p);
    if(to==0&&height_>config_.charge_height)return false;
    if(dist>rule_.range_m||!visible(a.pose.p,b.pose.p))return false;
    const bool blocking=to==0&&stance_==NAUTILUS_GUARD&&(dist<.001||angular(b.pose.f,toward(b.pose.p,a.pose.p))<=std::numbers::pi/2);
    const auto angle=dist<.001?0.:angular(a.pose.f,toward(a.pose.p,b.pose.p))*180/std::numbers::pi;
    const auto height=from==0||to==0?height_:0.;
    co::AttackInput input{{COMBAT_HIT_GEOMETRY,0,static_cast<float>(std::hypot(dist,height)),static_cast<float>(angle),roll()},
        {source.effective_attributes.attack,roll()},
        {target.effective_attributes.defense,0,blocking?1.f:0.f,static_cast<float>(config_.guard_damage_factor),0}};
    co::AttackResult result{};
    require(co::resolve_attack(rule_,input,result)==COMBAT_OK,"combat resolve");
    if(!result.hit)return false;
    co::EffectResult effect{};
    require(co::calculate_effect({target.health,target.effective_attributes.max_health,-result.final_damage},effect)==COMBAT_OK,"combat effect");
    const auto change=value(characters_.apply_health_delta(b.id,effect.applied_delta));
    if(change.died){
        if(to==0){respawn(0);say(NAUTILUS_RESPAWN);}
        else{b.pose=b.nest;b.mode=NAUTILUS_REST;b.timer=config_.rest;say(NAUTILUS_ANIMAL_REST);}
    }else if(to==0)say(result.blocked?NAUTILUS_BLOCKED:NAUTILUS_HURT);
    else if(b.kind==NAUTILUS_RABBIT){
        b.pose.f=scale(toward(b.pose.p,a.pose.p),-1);b.mode=NAUTILUS_FLEE;b.timer=1.2;say(NAUTILUS_RABBIT_FLEE);
    }else{prepare(to,from);say(NAUTILUS_BEAST_WINDUP);}
    return true;
}
void Game::prepare(size_t beast,size_t target){
    auto& a=actors_[beast];const auto& b=actors_[target];
    if(distance(a.pose.p,b.pose.p)>.001)a.pose.f=toward(a.pose.p,b.pose.p);
    a.target=target;a.mode=NAUTILUS_WINDUP;a.timer=config_.windup;
}
void Game::primary_action(){
    const auto loadout=value(equipment_.get_loadout(actors_[0].id));
    const auto item=loadout.items[static_cast<size_t>(eq::Slot::main_hand)];
    // 当前主动作依赖主手工具；空槽或不支持的工具不执行。
    if(!item||item!=tool_)return;
    if(swing_>0||stance_==NAUTILUS_GUARD||(flags_&NAUTILUS_INPUT_SECONDARY))return;
    swing_=config_.tool_windup+config_.tool_recovery;say(NAUTILUS_SWING);
}
void Game::strike(){
    std::vector<size_t> targets;
    for(size_t i=1;i<actors_.size();++i)targets.push_back(i);
    std::stable_sort(targets.begin(),targets.end(),[&](size_t a,size_t b){
        return distance(actors_[0].pose.p,actors_[a].pose.p)<distance(actors_[0].pose.p,actors_[b].pose.p);
    });
    for(auto i:targets)if(actors_[i].mode!=NAUTILUS_REST&&hit(0,i))return;
    if(!gather_in_front())say(NAUTILUS_MISS);
}
void Game::jump(){
    if(height_>0||vertical_speed_>0||stance_==NAUTILUS_GUARD||stance_==NAUTILUS_CROUCH||
        (flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH)))return;
    vertical_speed_=config_.jump_speed;
}
void Game::step(double dt){
    ++tick_;set_time(universe_tick_+1);
    while(!actions_.empty()){
        const auto action=actions_.front();actions_.pop_front();
        switch(action){case NAUTILUS_INTERACT:interact();break;case NAUTILUS_PLANT:plant();break;
            case NAUTILUS_PRIMARY_ACTION:primary_action();break;
            case NAUTILUS_JUMP:jump();break;
            case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:trade(action);break;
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
    refresh_obstacles(); // 动态建筑变化在本固定步生效。
    const auto& c=config_;auto& player=actors_[0];
    if(vertical_speed_||height_){
        height_=std::max(0.,height_+vertical_speed_*dt-.5*c.gravity*dt*dt);
        vertical_speed_=height_>0?vertical_speed_-c.gravity*dt:0;
    }
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.movement_speed_mps;
    stance_=NAUTILUS_WALK;
    if(!height_&&(flags_&NAUTILUS_INPUT_SECONDARY)&&!swing_){stance_=NAUTILUS_GUARD;speed=c.crouch_speed;}
    else if(!height_&&(flags_&NAUTILUS_INPUT_CROUCH)){stance_=NAUTILUS_CROUCH;speed=c.crouch_speed;}
    else if((flags_&NAUTILUS_INPUT_SPRINT)&&walk_>0&&!swing_){stance_=NAUTILUS_SPRINT;speed=c.sprint_speed;}
    // 水域可涉水通行，但速度减半；建筑和种植仍需陆地。
    if(water_at(player.pose.p))speed*=.5;
    turn(player.pose,steer_*c.turn_speed*dt);
    if(walk_)move_player(walk_*speed*dt);
    const auto before=swing_;swing_=std::max(0.,before-dt);
    if(before>c.tool_recovery&&swing_<=c.tool_recovery)strike();
    const auto growth=environment_.plant_growth_multiplier;
    for(auto& bush:bushes_)bush.ready=std::max(0.,bush.ready-dt*growth);
    update_home(dt);
    update_ecology();
    for(size_t i=1;i<actors_.size();++i)update_animal(i,dt);
}
void Game::update_animal(size_t index,double dt){
    auto& a=actors_[index];const auto& c=config_;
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
        if(a.kind==NAUTILUS_BEAST&&!night){
            std::array<ai::Candidate,NAUTILUS_MAX_ACTORS> candidates{};
            uint32_t count=0;
            for(size_t i=2;i<actors_.size();++i)if(i!=index&&actors_[i].kind==NAUTILUS_BEAST){
                const auto& other=actors_[i];const auto dist=distance(a.pose.p,other.pose.p);
                candidates[count++]={other.id,static_cast<float>(dist),angle_to(other.pose.p),0,0,
                    other.mode==NAUTILUS_IDLE?(perceive(other.pose.p,rival_rule_.radius_m)|AI_ALIVE|AI_HOSTILE):0u,0};
            }
            const auto self=value(characters_.get_snapshot(a.id));
            ai::Intent intent{};
            require(ai::decide(rival_rule_,{0,count,self.health/self.effective_attributes.max_health,0,rival_rule_.radius_m,1},
                std::span<const ai::Candidate>(candidates).first(count),intent)==AI_OK,"AI rival decision");
            if(intent.action==AI_ATTACK)for(size_t i=2;i<actors_.size();++i)
                if(i!=index&&actors_[i].id==intent.target_id){prepare(index,i);break;}
        }
        return;
    }
    if(a.mode==NAUTILUS_WINDUP&&!a.timer){a.mode=NAUTILUS_CHARGE;a.timer=.8;}
    if(a.mode==NAUTILUS_CHARGE){
        if(actors_[a.target].mode!=NAUTILUS_REST&&distance(a.pose.p,actors_[a.target].pose.p)<1.35&&hit(index,a.target)){
            a.mode=NAUTILUS_RECOVER;a.timer=1;return;
        }
        if(!move_pose(a.pose,dt*c.charge_speed,false)){a.mode=NAUTILUS_STUNNED;a.timer=2;return;}
    }
    if(a.mode==NAUTILUS_FLEE)move_pose(a.pose,dt*3,true);
    if(!a.timer){if(a.mode==NAUTILUS_REST)respawn(index);a.mode=NAUTILUS_IDLE;}
}
nautilus_error Game::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action){
    if(walk<-1||walk>1||steer<-1||steer>1||flags>7||action>NAUTILUS_EQUIP_BASIC_TOOL)return NAUTILUS_INVALID_ARGUMENT;
    if(action&&actions_.size()>=64)return NAUTILUS_QUEUE_FULL;
    if(action)actions_.push_back(action);
    walk_=walk;steer_=steer;flags_=flags;return NAUTILUS_OK;
}
uint32_t Game::update(double elapsed_ms){
    const auto steps=clock_.accumulate(elapsed_ms);
    for(uint32_t i=0;i<steps;++i)step(.02);
    return steps;
}
void Game::pause(){clock_.reset();actions_.clear();walk_=steer_=0;flags_=0;}
nautilus_snapshot Game::snapshot() const {
    nautilus_snapshot out{};
    out.actor_count=static_cast<uint32_t>(actors_.size());
    for(size_t i=0;i<actors_.size();++i){
        const auto& a=actors_[i];const auto s=value(characters_.get_snapshot(a.id));
        out.actors[i]={a.pose.p,a.pose.f,a.id,s.health,s.effective_attributes.max_health,s.effective_attributes.attack,a.kind,a.mode,0};
    }
    out.rock=rock_;out.home=home_;out.radius=config_.radius;out.height=height_;out.swing=swing_;
    out.swing_duration=config_.tool_windup+config_.tool_recovery;
    out.tick=tick_;out.friendship=friendship_;out.berries=berries();out.stance=stance_;out.message=message_;out.bush_count=static_cast<uint32_t>(bushes_.size());
    return out;
}
uint32_t Game::read_events(std::span<nautilus_event> out){
    uint32_t written=0;while(written<out.size()&&!events_.empty()){out[written++]=events_.front();events_.pop_front();}return written;
}
}
