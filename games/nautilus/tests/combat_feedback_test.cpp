#include "local_game.hpp"
#include "gamekit/character/template_loader.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/ecs/systems/combat_system.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

// 隔离战斗时序与障碍物分布：本测试让几何查询全部通行；碰撞由原有独立测试覆盖。
static int32_t clear_query(void*,const double*,const double*,uint32_t,double,double,int32_t){return 0;}

// 绕过几何预筛，直接重放同一接触，验证权威结算不会重复扣血。
static void check_contact_replay(const std::filesystem::path& root,const Config& config){
    namespace ch=gamekit::character;
    ch::CharacterManager characters;
    auto definition=ch::load_template(root/"config/actors/characters/player.yaml");
    CHECK(definition&&characters.register_template(std::move(definition.value))==ch::CharacterError::none);
    ActorWorld actors;
    for(ActorId id:{1,2,3}){
        CHECK(characters.create(id,"nautilus_player",id==1?"settlers":"raiders")==ch::CharacterError::none);
        CHECK(actors.append(ActorRuntime(id)));
    }
    auto& source=actors[0];
    CHECK(actors.acquire(source.id,1,1));
    InventorySystem inventory(characters,config);inventory.load_templates(root);
    AbilitySystem abilities;abilities.load(root);
    WeaponSystem weapons;weapons.load(root,abilities);
    CombatSystem combat(42);combat.load_rules(root);
    ActionEffects effects{nullptr,nullptr,nullptr,[](void*,uint32_t){}};
    ActionSystem actions(config,actors,characters,inventory,weapons,abilities,
        load_action_policies(root/"config/action/policies.yaml"),load_status_rules(root/"config/combat/status_effects.yaml"),
        effects,surface_spatial_rules(config.radius));
    const auto health=[&](ActorId id){return characters.get_snapshot(id).value.resources.at("health");};
    const auto strike=[&]{
        CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,UINT64_MAX,{},source.id}));
        HitFacts hit;
        hit.action_serial=source.action.state.body().serial();
        hit.attack=3;
        hit.external_contact=true;
        CHECK(!combat.settle(characters,actions,config,source,actors[1],hit,{}));
        for(int i=0;i<50&&actions.execution(source).phase!=AbilityPhase::active;++i)
            ActorSimulation::advance_weapon(source,actions,{},{},false);
        CHECK(actions.execution(source).phase==AbilityPhase::active);
        return hit;
    };
    const auto hp=health(2);
    const auto first=strike();
    CHECK(combat.settle(characters,actions,config,source,actors[1],first,{}));
    CHECK(!combat.settle(characters,actions,config,source,actors[1],first,{}));
    CHECK(health(2)==hp-3);
    CHECK(actors.release(source.id,1,ControllerKind::none));
    actions.clear_actor_actions(source);
    CHECK(!combat.settle(characters,actions,config,source,actors[2],first,{}));
    CHECK(actors.acquire(source.id,1,2));
    const auto next=strike();
    CHECK(next.action_serial!=first.action_serial);
    CHECK(combat.settle(characters,actions,config,source,actors[1],next,{}));
    // 旧序号不得重置当前去重记录，同一挥击仍可命中不同目标。
    CHECK(!combat.settle(characters,actions,config,source,actors[2],first,{}));
    CHECK(!combat.settle(characters,actions,config,source,actors[1],next,{}));
    CHECK(combat.settle(characters,actions,config,source,actors[2],next,{}));
    CHECK(health(2)==hp-6&&health(3)==hp-3);
}

// 模拟引擎挂点采样，不直接返回命中结论。接触与空挥均由公共 C++ 几何判定。
struct PoseProbe{uint64_t id;unsigned calls=0;bool contact=false;Vec3 center{};};
static int32_t pose_probe(void* user,const nautilus_pose_sample_request* q,nautilus_socket_frame* out){
    auto& probe=*static_cast<PoseProbe*>(user);++probe.calls;
    const auto up=scale(q->origin,1/std::sqrt(dot(q->origin,q->origin)));
    const auto f=q->forward;
    const Vec3 right{f.y*up.z-f.z*up.y,f.z*up.x-f.x*up.z,f.x*up.y-f.y*up.x};
    // 命中模式让刃线穿过受击胶囊中部；空挥模式将刃线放在角色上方四米。
    const auto origin=probe.contact?add(probe.center,scale(up,-.2)):add(q->origin,scale(up,4.));
    *out={origin,right,up,f};
    return 0;
}
static void step_sampled_attack(LocalGame& game,PoseProbe& probe){
    std::vector<nautilus_hurt_body> bodies(game->actor_count());
    for(int i=0;i<50&&(!i||game->attack_state().stage!=NAUTILUS_ATTACK_IDLE);++i){
        // 固定步外获取权威胶囊；采样回调内不反向调用游戏接口。
        game->read_hurt_bodies(bodies);
        bool found=false;
        for(const auto& body:bodies)if(body.id==probe.id){
            probe.center=scale(add(body.a,body.b),.5);found=true;break;
        }
        CHECK(found);
        CHECK(game.update(20)==1);
    }
}

// 同一只向浆果丛横移的兔子：放慢箭速以区分瞄准旧位置和瞄准预计到达点。
static void bow_flight(const std::filesystem::path& root,bool lead,bool behind_house){
    LocalGame stock(root,42);stock.grant_starter_items();
    std::vector<nautilus_hurt_body> debug(stock->actor_count());
    stock->read_hurt_bodies(debug);
    CHECK(debug[0].alert_range_m==0&&debug[1].alert_range_m==0);
    CHECK(debug[2].alert_range_m==load_config(root/"world.yaml").beast_alert_range_m);
    for(const auto& item:stock->player_inventory().items)
        if(std::string_view(item.definition_id)=="nautilus_bow")CHECK(stock->equip_item(item.id)==NAUTILUS_OK);
    const auto config=load_config(root/"world.yaml");
    const Planet terrain(root,NAUTILUS_FOREST,42,config.radius);
    auto player=stock.capture_player();
    player.p=place(behind_house?0.:-8.,behind_house?-6.:2.,config.radius).p;
    const auto rabbit=stock->snapshot().actors[1];
    auto progress=stock->capture_planet(0);
    const auto berry=progress.bushes[0].p=place(-9,-3,config.radius).p;
    Pose predicted{rabbit.p,toward(rabbit.p,berry)};
    if(lead)advance(predicted,(angular(rabbit.p,berry)*config.radius-1.55)/config.radius);
    player.f=toward(player.p,predicted.p);
    LocalGame game(root,42);CHECK(game.restore_player_and_planet(player,progress));
    game.set_spatial_query({clear_query,nullptr});
    std::ifstream input(root/"config/combat/weapons.yaml");std::string yaml,line;
    while(std::getline(input,line))yaml+=(line.starts_with("          speed_mps:")?"          speed_mps: 3":line)+"\n";
    game.apply_tuning(NAUTILUS_TUNING_WEAPONS,yaml.c_str(),false);
    for(int tick=0;tick<9000;tick+=50){
        game.set_time(tick);
        if(game->home_state().day_fraction>.35&&game->home_state().day_fraction<.65&&game->planet_state().weather!=NAUTILUS_STORM)break;
    }
    const auto origin=scale(player.p,config.radius+terrain.height(player.p)+1.15);
    const auto aim=scale(predicted.p,config.radius+terrain.height(predicted.p)+.35);
    const Vec3 delta{aim.x-origin.x,aim.y-origin.y,aim.z-origin.z};
    CHECK(game->submit_input(0,0,NAUTILUS_INPUT_BOW_AIM,0)==NAUTILUS_OK);
    std::vector<nautilus_actor_combat_frame> frames(game->combat_actor_count());
    for(double pitch:{.6,.2}){
        const auto dir=add(scale(player.f,std::cos(pitch)),scale(player.p,std::sin(pitch)));
        game->set_aim_ray(origin,dir);game.update(20);game->read_combat_actors(frames);
        CHECK(dot(frames[0].action_direction,dir)>.999);
    }
    game->set_aim_ray(origin,scale(delta,1/std::sqrt(dot(delta,delta))));
    CHECK(game->submit_input(0,0,NAUTILUS_INPUT_BOW_AIM,NAUTILUS_ATTACK_PRESS)==NAUTILUS_OK);
    CHECK(game->submit_input(0,0,NAUTILUS_INPUT_BOW_AIM,NAUTILUS_ATTACK_RELEASE)==NAUTILUS_OK);
    game.update(20);
    CHECK(game->arrow_count()==1&&game->snapshot().actors[1].hp==rabbit.hp);
    for(int i=0;i<900&&game->arrow_count();++i)game.update(20);
    const auto after=game->snapshot().actors[1];
    CHECK(!game->arrow_count());
    CHECK(angular(after.p,rabbit.p)*config.radius>.3);
    CHECK((after.hp<rabbit.hp)==(lead&&!behind_house));
}
int main(int argc,char** argv){
    CHECK(argc==3);
    const std::filesystem::path root(argv[1]);
    const auto config=load_config(root/"world.yaml");
    check_contact_replay(root,config);
    bow_flight(root,false,false);
    bow_flight(root,true,false);
    bow_flight(root,true,true);
    // 白昼且无障碍遮挡时，旧版野怪会相互选敌。玩家不输入，连续模拟 30 秒，
    // 验证所有动物的 ID、生命值、战斗模式与命中事件均无互斗副作用。
    LocalGame peaceful(std::filesystem::path(argv[2]),42);
    peaceful.set_spatial_query({clear_query,nullptr});
    bool daylight=false;
    for(uint64_t tick=0;tick<180*50;tick+=50){
        peaceful.set_time(tick);
        const auto day=peaceful->home_state().day_fraction;
        if(day>.3&&day<.7&&peaceful->planet_state().weather!=NAUTILUS_STORM){daylight=true;break;}
    }
    CHECK(daylight);
    const auto initial=peaceful->snapshot();
    std::array<nautilus_impact,256> peaceful_events{};
    for(int step=0;step<150;++step){
        CHECK(peaceful.update(200)==10);
        const auto current=peaceful->snapshot();
        CHECK(current.actor_count==initial.actor_count&&peaceful->read_impacts(peaceful_events)==0);
        for(size_t i=0;i<current.actors.size();++i){
            CHECK(current.actors[i].id==initial.actors[i].id&&current.actors[i].hp==initial.actors[i].hp);
            CHECK(current.actors[i].mode==NAUTILUS_IDLE);
        }
    }
    // 玩家停在警戒圈内且全程不输入。验证同一只壳角兽追近、预警、两次命中。
    LocalGame hostile(root,42);
    auto visitor=hostile.capture_player();
    const auto hunter=hostile->snapshot().actors[2];
    Pose approach{hunter.p,hunter.f};
    for(int degrees:{-61,-60,0,60,61,180}){
        auto probe=approach;
        turn(probe,degrees*std::numbers::pi/180.);
        advance(probe,1./config.radius);
        CHECK(in_enemy_view(approach,probe.p)==(std::abs(degrees)<=60));
    }
    // 在警戒锥内选择避开固定障碍的冲撞路径，保留真实碰撞查询。
    turn(approach,-std::numbers::pi/6.);
    advance(approach,(config.beast_charge_start_m+1.3)/config.radius);
    visitor.p=approach.p;visitor.f=approach.f;
    CHECK(hostile.restore_player_and_planet(visitor,hostile->capture_planet(0)));
    // 使用实际场景的参考碰撞与视线查询。
    hostile.update(20);
    CHECK(hostile->snapshot().actors[2].mode==NAUTILUS_CHASE);
    CHECK(angular(hostile->snapshot().actors[2].p,visitor.p)<angular(hunter.p,visitor.p));
    unsigned charges=0;
    bool warned=false;
    for(int i=0;i<350&&charges<2;++i){
        hostile.update(20);
        if(hostile->snapshot().actors[2].mode==NAUTILUS_WINDUP)warned=true;
        for(uint32_t j=0,n=hostile->read_impacts(peaceful_events);j<n;++j){
            const auto& event=peaceful_events[j];
            CHECK(event.target_kind==NAUTILUS_PLAYER&&event.attacker_kind==NAUTILUS_BEAST);
            if(event.attacker_id==hunter.id){
                CHECK(warned&&event.damage>0);
                ++charges;warned=false;
            }
        }
    }
    CHECK(charges==2&&hostile->snapshot().actors[0].hp<visitor.hp);

    // 只遮挡视线，允许角色正常移动。遮挡时不索敌，追击途中失去视线后走回巢穴。
    bool occluded=true;
    // 遮挡期间猎手会转向巡逻方向，目标仍须留在它转向后的视野内。
    Pose sightline{hunter.p,hunter.f};
    turn(sightline,55.*std::numbers::pi/180.);
    advance(sightline,(config.beast_charge_start_m+1.3)/config.radius);
    visitor.p=sightline.p;visitor.f=sightline.f;
    LocalGame retreat(root,42);
    CHECK(retreat.restore_player_and_planet(visitor,retreat->capture_planet(0)));
    retreat.set_spatial_query({[](void* user,const double*,const double*,uint32_t,double,double margin,int32_t)->int32_t{
        return *static_cast<bool*>(user)&&margin==0;
    },&occluded});
    retreat.update(20);
    CHECK(retreat->snapshot().actors[2].mode==NAUTILUS_IDLE);
    occluded=false;
    for(int i=0;i<20&&retreat->snapshot().actors[2].mode==NAUTILUS_IDLE;++i)retreat.update(20);
    CHECK(retreat->snapshot().actors[2].mode==NAUTILUS_CHASE);
    occluded=true;
    retreat.update(20);
    CHECK(retreat->snapshot().actors[2].mode==NAUTILUS_CHASE);
    for(int i=0;i<config.beast_min_chase_duration_s/.02&&retreat->snapshot().actors[2].mode==NAUTILUS_CHASE;++i)
        retreat.update(20);
    CHECK(retreat->snapshot().actors[2].mode==NAUTILUS_RETURN);
    for(int i=0;i<250&&retreat->snapshot().actors[2].mode==NAUTILUS_RETURN;++i)retreat.update(20);
    CHECK(retreat->snapshot().actors[2].mode==NAUTILUS_IDLE);
    CHECK(angular(retreat->snapshot().actors[2].p,hunter.p)*config.radius<=.3);
    CHECK(retreat->read_impacts(peaceful_events)==0);

    // 玩家冲刺拉开间距，最短时间内不因超距脱战。
    LocalGame leash(root,42);
    CHECK(leash.restore_player_and_planet(visitor,leash->capture_planet(0)));
    leash.set_spatial_query({clear_query,nullptr});
    leash.update(200);
    CHECK(leash->snapshot().actors[2].mode==NAUTILUS_CHASE);
    CHECK(leash->submit_input(1,0,NAUTILUS_INPUT_SPRINT,0)==NAUTILUS_OK);
    bool disengaged=false;
    for(int i=0;i<750&&!disengaged;++i){
        leash.update(20);
        disengaged=leash->snapshot().actors[2].mode==NAUTILUS_RETURN;
        if(.2+(i+1)*.02<config.beast_min_chase_duration_s)CHECK(!disengaged);
    }
    CHECK(disengaged&&angular(leash->snapshot().actors[0].p,leash->snapshot().actors[2].p)*config.radius>config.beast_leash_m);
    LocalGame game(root,42);
    CHECK(game->equip_item(game->player_inventory().items.front().id)==0);
    const auto target=game->snapshot().actors[2];
    const auto spawn=game.capture_player();
    auto player=spawn;
    Pose start{target.p,toward(target.p,spawn.p)};
    advance(start,1./config.radius);
    player.p=start.p;player.f=toward(start.p,target.p);
    CHECK(game.restore_player_and_planet(player,game->capture_planet(0)));
    game.set_spatial_query({clear_query,nullptr});
    const auto source=game->snapshot().actors[0].id;
    CHECK(game->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,target.id)==NAUTILUS_OK);
    game.update(20);
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_WINDUP);
    std::array<nautilus_impact,256> events{};
    CHECK(game->read_impacts(events)==0&&game->snapshot().actors[2].hp==target.hp);
    // 每次最多补算十步；逐步推进直至第一次实际命中。
    uint32_t count=0;nautilus_impact first{};
    for(int i=0;i<50&&!count;++i){
        game.update(20);
        for(uint32_t j=0,n=game->read_impacts(events);j<n;++j)
            if(events[j].attacker_id==source){first=events[j];++count;}
    }
    CHECK(count==1&&first.target_id==target.id&&first.damage==5);
    CHECK((first.flags&NAUTILUS_IMPACT_STAGGER)&&valid_unit(first.p)&&valid_unit(first.direction));
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_ACTIVE);
    CHECK(game->snapshot().actors[2].hp==target.hp-first.damage);
    // 击退受碰撞接口控制，位移不超过配置；硬直期间不会推进 AI 反击计时。
    for(int i=0;i<10;++i)game.update(20);
    auto after=game->snapshot().actors[2];
    CHECK(angular(first.p,after.p)*config.radius>0.01);
    CHECK(angular(first.p,after.p)*config.radius<=config.knockback_m+.01);
    CHECK(after.mode==NAUTILUS_WINDUP);
    for(uint32_t i=0,n=game->read_impacts(events);i<n;++i)CHECK(events[i].attacker_id!=source);
    CHECK(game->read_impacts(events)==0);
    // 重新发起攻击，逐步推进，最终击杀事件保留真实死亡地点；不要求目标回到巢穴。
    bool killed=false;
    for(int attack=0;attack<8&&!killed;++attack){
        for(int i=0;i<100&&game->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)game.update(20);
        CHECK(game->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,target.id)==NAUTILUS_OK);
        for(int i=0;i<100&&!killed;++i){
            game.update(20);
            for(uint32_t j=0,n=game->read_impacts(events);j<n;++j){
                const auto& e=events[j];
                if(e.target_id==target.id&&(e.flags&NAUTILUS_IMPACT_KILLED)){
                    const auto dead=game->snapshot().actors[2];
                    CHECK(dead.mode==NAUTILUS_REST&&dead.hp==0&&dead.id==target.id);
                    CHECK(angular(dead.p,e.p)*config.radius<.001);
                    killed=true;
                }
            }
            if(game->attack_state().stage==NAUTILUS_ATTACK_IDLE)break;
        }
    }
    CHECK(killed);
    // 注册挂点采样器后，即使目标在数值范围内也不得隔空扣血。
    LocalGame swept(root,42);CHECK(swept.restore_player_and_planet(player,swept->capture_planet(0)));
    swept.set_spatial_query({clear_query,nullptr});PoseProbe probe{swept->snapshot().actors[2].id};
    swept.set_pose_sampler(pose_probe,&probe);
    CHECK(swept->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,probe.id)==0);
    step_sampled_attack(swept,probe);
    CHECK(probe.calls>0&&swept->snapshot().actors[2].hp==target.hp);
    for(uint32_t i=0,n=swept->read_impacts(events);i<n;++i)
        CHECK(events[i].attacker_id!=swept->snapshot().actors[0].id);
    probe.contact=true;probe.calls=0;
    CHECK(swept->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,probe.id)==0);
    step_sampled_attack(swept,probe);
    CHECK(probe.calls>0&&swept->snapshot().actors[2].hp==target.hp-5);
    unsigned contacts=0;
    for(uint32_t i=0,n=swept->read_impacts(events);i<n;++i)
        if(events[i].attacker_id==swept->snapshot().actors[0].id){++contacts;CHECK(events[i].target_id==probe.id&&(events[i].flags&NAUTILUS_IMPACT_CONTACT));}
    CHECK(contacts==1);
    // 重击需要剑/斧；使用真实装备接口确认体力、时序及重击标志。
    LocalGame heavy(root,42);heavy.grant_starter_items();
    const auto pack=heavy->player_inventory();
    for(const auto& item:pack.items)if(std::string_view(item.definition_id)=="nautilus_sword"&&item.slot!=NAUTILUS_SLOT_MAIN_HAND)CHECK(heavy->equip_item(item.id)==0);
    const auto stamina=heavy->player_attributes().stamina;
    CHECK(heavy->submit_input(0,0,0,NAUTILUS_HEAVY_ATTACK)==0);heavy.update(20);
    CHECK(heavy->attack_state().heavy==1&&heavy->attack_state().windup_s>.18);
    CHECK(heavy->player_attributes().stamina<stamina);
    return 0;
}
