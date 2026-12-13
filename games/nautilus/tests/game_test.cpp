#include "building_ids.hpp"
#include <algorithm>
#include "local_game.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <fstream>
#include <iterator>
#include <string>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const auto root=std::filesystem::path(argv[1]);
    LocalGame game(root,42);
    auto initial=game->snapshot();
    CHECK(initial.actors[0].hp==30&&initial.actors[0].attack==4&&initial.berries==0&&initial.bush_count==1);
    CHECK(initial.actors[1].hp==12&&initial.actors[2].attack==8);
    const auto config=load_game_config(root);
    CHECK(initial.actor_count==56);
    unsigned rabbits=0,beasts=0;
    for(uint32_t i=1;i<initial.actor_count;++i){rabbits+=initial.actors[i].kind==NAUTILUS_APPEARANCE_RABBIT;beasts+=initial.actors[i].kind==NAUTILUS_APPEARANCE_BEAST;}
    CHECK(rabbits==3&&beasts==52);
    LocalGame seeded(root,42);
    for(uint32_t i=0;i<initial.actor_count;++i)CHECK(angular(initial.actors[i].p,seeded->snapshot().actors[i].p)<1e-6);
    LocalGame stocked(root,42);stocked.grant_starter_items();
    // 新家园的剑已装备，普通工具仍在背包；保存、恢复不额外发放。
    CHECK(stocked->player_attributes().attack==8);
    unsigned sword_count=0,tool_count=0;
    for(const auto& row:stocked->player_inventory().items){
        if(std::string_view(row.definition_id)=="nautilus_sword"){++sword_count;CHECK(row.slot==NAUTILUS_SLOT_MAIN_HAND);}
        if(std::string_view(row.definition_id)=="nautilus_tool"){++tool_count;CHECK(row.slot==NAUTILUS_BAG_ITEM);}
    }
    CHECK(sword_count==1&&tool_count==1);
    LocalGame default_restored(root,42);CHECK(default_restored.restore_player_and_planet(stocked.capture_player(),stocked->capture_planet(0)));
    CHECK(default_restored->player_attributes().attack==8&&default_restored->player_inventory().items.size()==19);
    // 建造锤是独立的主手实例：快捷换装不改变背包总数，也不会触发攻击。
    CHECK(!default_restored->construction_tool_equipped());
    uint64_t hammer_item=0;
    for(const auto& item:default_restored->player_inventory().items)
        if(std::string_view(item.definition_id)==config.industry.construction.construction_tool)hammer_item=item.id;
    CHECK(hammer_item && default_restored->bind_quickslot_item(1,hammer_item)==NAUTILUS_OK);
    CHECK(default_restored->submit_input(0,0,0,NAUTILUS_QUICKSLOT_2)==NAUTILUS_OK);
    for(int i=0;i<40;++i) default_restored.update(20);
    CHECK(default_restored->construction_tool_equipped() && default_restored->instance_quickbar().held==hammer_item);
    CHECK(default_restored->player_attributes().attack==0);
    CHECK(default_restored->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION)==NAUTILUS_OK);
    default_restored.update(20);
    CHECK(default_restored->snapshot().swing==0);
    CHECK(stocked->snapshot().berries==10&&stocked->shop().seeds==10&&stocked->home_state().wood==20&&stocked->home_state().stone==20);
    auto kits=[](const LocalGame& game,uint32_t id){
        nautilus_build_option option{};
        CHECK(game->build_option(id,option));
        return option.owned;
    };
    CHECK(kits(stocked,test_buildings::bench)==2&&kits(stocked,test_buildings::cabin)==2&&stocked->shop().tool_owned==1);
    CHECK(stocked->submit_input(0,0,0,NAUTILUS_EQUIP_TOOL)==0);stocked.update(20);CHECK(stocked->snapshot().actors[0].attack==9);
    CHECK(stocked->submit_input(0,0,0,NAUTILUS_EQUIP_BASIC_TOOL)==0);stocked.update(20);CHECK(stocked->snapshot().actors[0].attack==5);
    LocalGame stocked_restored(root,42);CHECK(stocked_restored.restore_player_and_planet(stocked.capture_player(),stocked->capture_planet(0)));
    CHECK(stocked_restored->home_state().wood==20&&stocked_restored->shop().tool_owned==1);
    CHECK(stocked_restored->player_inventory().items.size()==19);
    // 任意物品可在三个独立背包中选择格号，读档保留名称及位置。
    auto pack=stocked_restored->player_inventory();
    CHECK(pack.state.bag_count==3&&pack.state.bag_slots==30);
    for(const auto& row:pack.items)if(std::string_view(row.definition_id)=="nautilus_wood")
        CHECK(stocked_restored->move_item(row.id,2,19)==0);
    CHECK(stocked_restored->rename_bag(2,"材料")==0);
    LocalGame layout_restored(root,42);CHECK(layout_restored.restore_player_and_planet(stocked_restored.capture_player(),stocked_restored->capture_planet(0)));
    CHECK(std::string_view(layout_restored->bag_names()[2])=="材料");
    for(const auto& row:layout_restored->player_inventory().items)if(std::string_view(row.definition_id)=="nautilus_wood")
        CHECK(row.bag_index==2&&row.slot_index==19&&row.quantity==20);
    const auto defense=stocked_restored->player_attributes().defense;
    CHECK(defense>0&&stocked_restored->unequip_slot(NAUTILUS_SLOT_HEAD)==0);
    CHECK(stocked_restored->player_attributes().defense<defense);
    const auto items=stocked_restored->player_inventory().items;
    for(const auto& row:items)if(std::string_view(row.definition_id)=="nautilus_helmet")
        CHECK(stocked_restored->equip_item(row.id)==0);
    CHECK(stocked_restored->player_attributes().defense==defense);
    for(const auto& row:stocked_restored->player_inventory().items)if(std::string_view(row.definition_id)=="nautilus_sword")
        CHECK(stocked_restored->equip_item(row.id)==0);
    CHECK(stocked_restored->player_attributes().attack==8);
    CHECK(stocked_restored->unequip_slot(NAUTILUS_SLOT_MAIN_HAND)==0&&stocked_restored->player_attributes().attack==4);
    CHECK(stocked_restored->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION)==0);
    stocked_restored.update(20);CHECK(stocked_restored->snapshot().swing>0);
    LocalGame gear_saved(root,42);CHECK(gear_saved.restore_player_and_planet(stocked_restored.capture_player(),stocked_restored->capture_planet(0)));
    CHECK(gear_saved->snapshot().equipment_mask==stocked_restored->snapshot().equipment_mask);
    CHECK(game->submit_input(2,0,0,0)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(game.update(10)==0&&game.update(100)==5&&game.update(90)==5);
    CHECK(game->snapshot().tick==10);
    CHECK(game.update(1000)==10&&game->snapshot().tick==20);
    game.pause();CHECK(game.update(10)==0);
    CHECK(game->submit_input(0,0,0,NAUTILUS_INTERACT)==0);
    CHECK(game.update(10)==1&&game->snapshot().berries==1);
    CHECK(game->submit_input(0,0,0,NAUTILUS_PLANT)==0);
    CHECK(game.update(20)==1&&game->snapshot().berries==0&&game->snapshot().bush_count==2);
    auto saved=game.capture_player();auto world=game->capture_planet(game->snapshot().tick);
    LocalGame restored(root,42);CHECK(restored.restore_player_and_planet(saved,world));
    CHECK(restored->snapshot().bush_count==2&&restored->snapshot().actors[0].hp==30);
    auto bad=saved;bad.hp=0;
    LocalGame rejected(root,42);CHECK(!rejected.restore_player_and_planet(bad,world));
    CHECK(rejected->snapshot().bush_count==1&&rejected->snapshot().berries==0);
    auto traveler=Pose{};
    for(int i=0;i<1000;++i)advance(traveler,2*std::numbers::pi/1000);
    CHECK(traveler.p.y>.999999&&valid_pose(traveler));
    LocalGame turning(root,42);
    const auto origin=turning->snapshot().actors[0];
    for(const int steer:{1,-1}){
        CHECK(turning->submit_input(0,steer,0,0)==0);
        const auto before=turning->snapshot().actors[0];
        for(int i=0;i<20;++i)turning.update(20);
        const auto after=turning->snapshot().actors[0];
        CHECK(after.p.x==origin.p.x&&after.p.y==origin.p.y&&after.p.z==origin.p.z);
        CHECK(dot(before.f,after.f)<.999&&valid_pose({after.p,after.f}));
    }
    // 以初始朝向为基准，前进和倒退时的横向位移都应与左右输入同号。
    for(int walk:{1,-1})for(int steer:{-1,1}){
        LocalGame moving(root,42);
        const auto start=moving->snapshot().actors[0];
        Pose right{start.p,start.f};turn(right,std::numbers::pi/2);
        CHECK(moving->submit_input(walk,steer,0,0)==NAUTILUS_OK);
        moving.update(20);
        const auto end=moving->snapshot().actors[0];
        const Vec3 delta{end.p.x-start.p.x,end.p.y-start.p.y,end.p.z-start.p.z};
        CHECK(dot(delta,start.f)*walk>0);
        CHECK(dot(delta,right.f)*steer>0);
    }
    // 没有防御能力的工具不能进入格挡姿态，右键不会吞掉攻击。
    LocalGame no_guard(root,42);
    CHECK(no_guard->equip_item(no_guard->player_inventory().items.front().id)==0);
    CHECK(no_guard->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==NAUTILUS_OK);no_guard.update(20);
    CHECK(no_guard->snapshot().stance==NAUTILUS_WALK);
    CHECK(no_guard->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);no_guard.update(20);
    CHECK(no_guard->attack_state().stage!=NAUTILUS_ATTACK_IDLE);
    // 主手剑可独立格挡；松开后恢复正常攻击。
    LocalGame actions(root,42);actions.grant_starter_items();
    CHECK(actions->unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_OK);
    CHECK(actions->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==NAUTILUS_OK);
    actions.update(20);
    CHECK(actions->snapshot().stance==NAUTILUS_GUARD&&actions->snapshot().swing==0);
    CHECK(actions->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,NAUTILUS_PRIMARY_ACTION)==NAUTILUS_OK);
    actions.update(20);CHECK(actions->snapshot().swing==0);
    CHECK(actions->submit_input(0,0,0,0)==NAUTILUS_OK);
    actions.update(20);CHECK(actions->snapshot().stance==NAUTILUS_WALK);
    CHECK(actions->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION)==NAUTILUS_OK);
    // 自动接敌期间旧快照故意隐藏挥击进度，验证真实攻击状态而不是要求立即挥刀。
    actions.update(20);CHECK(actions->attack_state().stage==NAUTILUS_ATTACK_APPROACH||
        actions->attack_state().stage==NAUTILUS_ATTACK_WINDUP||actions->attack_state().stage==NAUTILUS_ATTACK_ACTIVE);
    CHECK(actions->submit_input(0,0,0,19)==NAUTILUS_INVALID_ARGUMENT);
    // 根运动在固定步推进，普通前进/转向不能叠加，暂停清除未完成动作。
    LocalGame dodging(root,42), batched_dodge(root,42);
    const auto start_dodge=dodging->snapshot().actors[0];
    CHECK(dodging->submit_input(1,1,0,NAUTILUS_DODGE_FORWARD)==NAUTILUS_OK);
    CHECK(batched_dodge->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==NAUTILUS_OK);
    const int dodge_steps=static_cast<int>(std::ceil(load_game_config(root).dodge_duration_s/.02-1e-9));
    for(int i=0;i<dodge_steps;++i)dodging.update(20);
    batched_dodge.update(200);batched_dodge.update((dodge_steps-10)*20);
    const auto end_dodge=dodging->snapshot(),end_batch=batched_dodge->snapshot();
    CHECK(end_dodge.stance==NAUTILUS_DODGE&&end_dodge.dodge_phase==1);
    CHECK(angular(end_dodge.actors[0].p,end_batch.actors[0].p)<1e-6);
    CHECK(angular(start_dodge.p,end_dodge.actors[0].p)*end_dodge.radius>.05);
    CHECK(angular(start_dodge.p,end_dodge.actors[0].p)*end_dodge.radius<=load_game_config(root).dodge_distance_m+1e-6);
    dodging.pause();CHECK(dodging->snapshot().dodge_phase<0&&dodging->snapshot().stance==NAUTILUS_WALK);
    // 测试不受随机障碍影响：清除几何遮挡，仅测米制位移及方向；硬障碍仍由下方独立测试覆盖。
    const auto no_obstacle=[](void*,const double*,const double*,uint32_t,double,double,int32_t)->int32_t{return 0;};
    const auto dodge_cfg=load_game_config(root);
    CHECK(dodge_cfg.dodge_distance_m==3.5&&dodge_cfg.step_dodge_distance_m==2.0);
    for(const auto kind:{NAUTILUS_DODGE_FORWARD,NAUTILUS_STEP_EVADE}){
        for(double angle:{0.,std::numbers::pi/2,-std::numbers::pi/2,std::numbers::pi}){
            LocalGame directional(root,42);directional.set_spatial_query({no_obstacle,nullptr});
            const auto initial=directional->snapshot().actors[0];
            Pose aim{initial.p,initial.f};turn(aim,angle);
            CHECK(directional->submit_input(1,0,0,kind)==0);
            directional->set_motion(aim.f,initial.f,kind);
            CHECK(directional->submit_input(0,0,0,0)==0);directional->set_motion({},initial.f,0);
            const double duration=kind==NAUTILUS_STEP_EVADE?dodge_cfg.step_dodge_duration_s:dodge_cfg.dodge_duration_s;
            const double expected=kind==NAUTILUS_STEP_EVADE?dodge_cfg.step_dodge_distance_m:dodge_cfg.dodge_distance_m;
            for(int i=0;i<static_cast<int>(std::ceil(duration/.02-1e-9));++i)directional.update(20);
            const auto result=directional->snapshot();
            CHECK(result.stance==(kind==NAUTILUS_STEP_EVADE?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE)&&result.dodge_phase==1);
            const double moved=angular(initial.p,result.actors[0].p)*dodge_cfg.radius;
            // 水域减半，陆地完整位移；不允许原地播放动画。
            CHECK(moved>=expected*.49&&moved<=expected+.001);
            CHECK(dot(toward(initial.p,result.actors[0].p),aim.f)>.99);
            const auto expected_facing=transport_tangent(initial.p,result.actors[0].p,initial.f);
            CHECK(dot(result.actors[0].f,expected_facing)>.99999); // 翻滚和闪身均保持原朝向
            directional.update(20);
            CHECK(directional->snapshot().dodge_phase<0&&dot(directional->snapshot().actors[0].f,expected_facing)>.99999);
        }
    }
    LocalGame guarded_dodge(root,42);guarded_dodge.grant_starter_items();
    CHECK(guarded_dodge->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,NAUTILUS_DODGE_FORWARD)==NAUTILUS_OK);
    guarded_dodge.update(20);CHECK(guarded_dodge->snapshot().stance==NAUTILUS_GUARD);
    LocalGame harvesting(root,42);
    auto gatherer=harvesting.capture_player();
    gatherer.f=toward(gatherer.p,harvesting->resources()[0].p);
    CHECK(harvesting.restore_player_and_planet(gatherer,harvesting->capture_planet(0)));
    harvesting.grant_starter_items();
    bool has_axe=false;
    for(const auto& item:harvesting->player_inventory().items)if(std::string_view(item.definition_id)=="nautilus_axe"){
        CHECK(harvesting->equip_item(item.id)==NAUTILUS_OK);has_axe=true;
    }
    CHECK(has_axe);
    const auto wood_before=harvesting->home_state().wood;
    CHECK(harvesting->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION)==NAUTILUS_OK);
    harvesting.update(20);
    std::vector<nautilus_actor_combat_frame> harvest_frames(harvesting->combat_actor_count());
    harvesting->read_combat_actors(harvest_frames);
    CHECK(harvest_frames[0].gear==NAUTILUS_GEAR_AXE+1&&dot(harvest_frames[0].action_direction,gatherer.f)>.9);
    for(int step=0;step<50&&harvesting->home_state().wood==wood_before;++step)harvesting.update(20);
    CHECK(harvesting->home_state().wood==wood_before+1&&harvesting->resources()[0].ready>0);
    CHECK(harvesting->snapshot().message==NAUTILUS_GATHERED);
    // 从障碍物外侧朝中心冲刺，必须停在足迹之外，且能够后退离开。
    const auto collision_config=load_game_config(root);
    auto check_block=[&](LocalGame& g,Vec3 center,double radius){
        // 几何测试隔离战斗/死亡重生：原断言不放宽，单独的战斗测试继续覆盖主动攻击与复活。
        auto behaviors=YAML::LoadFile((root/"config/definitions/behaviors/profiles.yaml").string())["definitions"];
        for(auto row:behaviors){
            if(row["id"].Scalar()=="hunt"){
                row["charge_start_m"]=0.05;row["alert_range_m"]=0.1;row["leash_m"]=0.2;
            }else if(row["id"].Scalar()=="defend")row["alert_range_m"]=0.1;
        }
        g.apply_section("definitions.profiles",YAML::Dump(behaviors).c_str(),false);
        const double stop=radius+collision_config.player_radius_m;
        const auto before=g->snapshot().actors[0];
        CHECK(angular(before.p,center)*collision_config.radius>stop);
        CHECK(g->submit_input(1,0,NAUTILUS_INPUT_SPRINT,0)==0);
        for(int n=0;n<30;++n){
            g.update(200);
            CHECK(g->snapshot().actors[0].id==before.id);
            CHECK(angular(g->snapshot().actors[0].p,center)*collision_config.radius>=stop-1e-6);
        }
        const double final=angular(g->snapshot().actors[0].p,center)*collision_config.radius;
        CHECK(final<stop+.15);
        CHECK(g->submit_input(-1,0,0,0)==0);g.update(200);
        CHECK(angular(g->snapshot().actors[0].p,center)*collision_config.radius>final+.1);
    };
    auto approach=[&](LocalGame& g,Vec3 center,double radius){
        auto player=g.capture_player();
        Pose start{center,scale(toward(center,Pose{}.p),radius>.3?-1.:1.)};
        // 围墙从内侧接近，树石从远离院落的一侧接近，避免把测试初值放在障碍内部。
        advance(start,(radius+collision_config.player_radius_m+.6)/collision_config.radius);
        player.p=start.p;player.f=toward(start.p,center);
        CHECK(g.restore_player_and_planet(player,g->capture_planet(0)));
    };
    LocalGame house_collision(root,42);
    const auto house=*std::find_if(house_collision->scenery().begin(),house_collision->scenery().end(),[](auto row){return row.kind==NAUTILUS_SCENERY_HOME_WALL&&std::abs(row.p.x)<1e-9;});
    CHECK(house.kind==NAUTILUS_SCENERY_HOME_WALL);
    approach(house_collision,house.p,house.radius_m);
    check_block(house_collision,house.p,house.radius_m);
    // 贴住房屋后仍能斜向前进或倒退；相反侧输入沿相反方向滑动。
    for(int walk:{1,-1})for(double angle:{.5,-.5}){
        LocalGame sliding(root,42);
        Pose contact{house.p,toward(house.p,Pose{}.p)};
        advance(contact,(house.radius_m+collision_config.player_radius_m+.001)/collision_config.radius);
        contact.f=toward(contact.p,house.p);
        turn(contact,angle);
        const auto motion=contact.f;
        if(walk<0)contact.f=scale(contact.f,-1);
        auto player=sliding.capture_player();player.p=contact.p;player.f=contact.f;
        CHECK(sliding.restore_player_and_planet(player,sliding->capture_planet(0)));
        CHECK(sliding->submit_input(walk,0,0,0)==0);
        for(int i=0;i<5;++i){
            sliding.update(20);
            const auto actor=sliding->snapshot().actors[0];
            CHECK(angular(actor.p,house.p)*collision_config.radius>=house.radius_m+collision_config.player_radius_m-1e-6);
            CHECK(dot(actor.f,contact.f)>.99);
        }
        const auto end=sliding->snapshot().actors[0].p;
        CHECK(angular(contact.p,end)*collision_config.radius>.025);
        CHECK(dot(toward(contact.p,end),motion)>.25);
    }
    // 用现有引擎无关障碍物查询验证闪避根运动不穿过房屋。
    const auto dodge_stop=house.radius_m+collision_config.player_radius_m;
    LocalGame dodge_collision(root,42);
    auto dodge_player=dodge_collision.capture_player();
    Pose dodge_start{house.p,toward(house.p,Pose{}.p)};
    advance(dodge_start,(dodge_stop+.08)/collision_config.radius);
    dodge_player.p=dodge_start.p;dodge_player.f=toward(dodge_start.p,house.p);
    CHECK(dodge_collision.restore_player_and_planet(dodge_player,dodge_collision->capture_planet(0)));
    CHECK(dodge_collision->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==NAUTILUS_OK);
    for(int i=0;i<19;++i){
        dodge_collision.update(20);
        CHECK(angular(dodge_collision->snapshot().actors[0].p,house.p)*collision_config.radius>=dodge_stop-1e-6);
    }
    CHECK(angular(dodge_collision->snapshot().actors[0].p,house.p)*collision_config.radius<dodge_stop+.08);
    LocalGame rock_collision(root,42);
    const auto rock=*std::find_if(rock_collision->scenery().begin(),rock_collision->scenery().end(),[](auto row){return row.kind==NAUTILUS_SCENERY_ROCK;});
    CHECK(rock.kind==NAUTILUS_SCENERY_ROCK);
    approach(rock_collision,rock.p,rock.radius_m);
    check_block(rock_collision,rock.p,rock.radius_m);
    LocalGame tree_collision(root,42);
    const auto tree=tree_collision->resources()[0];
    approach(tree_collision,tree.p,collision_config.tree_radius_m);
    CHECK(tree_collision->submit_input(0,0,0,NAUTILUS_GATHER_WOOD)==0);
    tree_collision.update(20);
    CHECK(tree_collision->resources()[0].ready>0);
    check_block(tree_collision,tree.p,collision_config.tree_radius_m);
    LocalGame scenery_collision(root,42),repeat_scenery(root,42);
    CHECK(scenery_collision->scenery().size()==repeat_scenery->scenery().size());
    for(size_t i=0;i<scenery_collision->scenery().size();++i){
        const auto& a=scenery_collision->scenery()[i];const auto& b=repeat_scenery->scenery()[i];
        CHECK(a.kind==b.kind&&a.p.x==b.p.x&&a.p.y==b.p.y&&a.p.z==b.p.z);
    }
    CHECK(scenery_collision->scenery().size()>100);
    LocalGame moving(root,42);
    CHECK(moving->submit_input(1,0,0,0)==0);
    for(int i=0;i<5;++i)moving.update(200);
    // 世界半径可以配置；以实际米制位移而不是旧小星球的单位向量阈值验收。
    CHECK(moving->snapshot().actors[0].p.z<0&&angular(Pose{}.p,moving->snapshot().actors[0].p)*collision_config.radius>1.5);
    CHECK(moving->submit_input(0,0,0,NAUTILUS_JUMP)==0);
    moving.update(20);CHECK(moving->snapshot().height>0);
    // 兔子经通用 AI 选择最近成熟果丛，向其移动；不要求平面坐标。
    LocalGame foraging(root,42);
    auto orchard=foraging->capture_planet(0);orchard.bushes[0].p=place(-9,-3,collision_config.radius).p;
    CHECK(foraging.restore_player_and_planet(foraging.capture_player(),orchard));
    // 明确选择白昼、非恶劣天气的测试时间，避免气候影响觅食断言。
    auto daytime=[](LocalGame& g){for(uint64_t tick=0;tick<180*50;tick+=50){g.set_time(tick);const auto day=g->home_state().day_fraction;if(day>.3&&day<.7&&g->planet_state().weather!=NAUTILUS_STORM)return;}std::exit(1);};
    daytime(foraging);auto berry=foraging->bushes()[0].p;
    const auto start_distance=angular(foraging->snapshot().actors[1].p,berry);
    for(int i=0;i<5;++i)foraging.update(200);
    CHECK(angular(foraging->snapshot().actors[1].p,berry)<start_distance);
    // 同一足迹验证 NPC 不向障碍内部推进；出生重叠允许退出，归巢/复活单独处理。
    LocalGame animal_collision(root,42);daytime(animal_collision);
    for(int n=0;n<200;++n){
        const auto previous=animal_collision->snapshot();animal_collision.update(20);
        const auto current=animal_collision->snapshot();
        for(size_t i=1;i<current.actor_count;++i){
            if(previous.actors[i].mode==NAUTILUS_REST||current.actors[i].mode==NAUTILUS_REST||previous.actors[i].id!=current.actors[i].id)continue;
            const auto check_footprint=[&](Vec3 p,double r){
                const double limit=r+collision_config.player_radius_m;
                const double old_distance=angular(previous.actors[i].p,p)*collision_config.radius;
                const double new_distance=angular(current.actors[i].p,p)*collision_config.radius;
                CHECK(new_distance>=limit-1e-5||new_distance>=old_distance-1e-5);
            };
            for(const auto& s:animal_collision->scenery())check_footprint(s.p,s.radius_m);
            for(const auto& s:animal_collision->resources())check_footprint(s.p,s.kind==NAUTILUS_WOOD?collision_config.tree_radius_m:collision_config.rock_radius_m);
        }
    }
    // 从真实存档恢复到兔子旁，检查喂食使用 Inventory。
    LocalGame feeding(root,42);auto food=feeding.capture_player();food.stacks.push_back({"nautilus_berry",1,0,1,food.stacks.front().item_id+1});
    auto rabbit=feeding->snapshot().actors[1];food.p=rabbit.p;food.f=rabbit.f;
    // 同时可喂食和采摘时，先消耗已有的果实，再允许空手采摘。
    auto garden=feeding->capture_planet(0);
    garden.bushes.front().p=rabbit.p;
    CHECK(feeding.restore_player_and_planet(food,garden));
    CHECK(feeding->submit_input(0,0,0,NAUTILUS_INTERACT)==0);feeding.update(20);
    CHECK(feeding->snapshot().berries==0&&feeding->snapshot().friendship==1);
    CHECK(feeding->bushes().front().ready==0);
    CHECK(feeding->submit_input(0,0,0,NAUTILUS_INTERACT)==0);feeding.update(20);
    CHECK(feeding->snapshot().berries==1&&feeding->snapshot().friendship==1);
    CHECK(feeding->bushes().front().ready>0&&(feeding->planet_state().collection_mask&NAUTILUS_FOUND_BERRY));
    LocalGame reloaded_garden(root,42);
    auto unknown_discovery=feeding.capture_player();
    unknown_discovery.collection_mask=128;
    CHECK(!reloaded_garden.restore_player_and_planet(unknown_discovery,garden));
    garden.friendship=9007199254740992ULL;
    CHECK(!reloaded_garden.restore_player_and_planet(food,garden));
    CHECK(reloaded_garden.restore_player_and_planet(feeding.capture_player(),feeding->capture_planet(feeding->snapshot().tick)));
    CHECK(reloaded_garden->snapshot().friendship==1&&reloaded_garden->planet_state().collection_mask==feeding->planet_state().collection_mask);
    // 固定站位触发真实 Combat、Character 与 Equipment 联动。
    LocalGame fighting(root,42);CHECK(fighting->equip_item(fighting->player_inventory().items.front().id)==0);daytime(fighting);auto combat_save=fighting.capture_player();
    const auto pose=place(4,-5,collision_config.radius);
    const auto beast=fighting->snapshot().actors[2];
    combat_save.p=pose.p;combat_save.f=toward(pose.p,beast.p);
    CHECK(fighting.restore_player_and_planet(combat_save,fighting->capture_planet(0)));
    CHECK(fighting->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,beast.id)==0);
    fighting.update(100);CHECK(fighting->snapshot().actors[2].hp==12);
    fighting.update(100);
    CHECK(fighting->snapshot().actors[2].hp==7&&fighting->snapshot().actors[2].mode==NAUTILUS_WINDUP);
    // 命中事件与实际扣血一致；同一攻击只产生一次，读取后不会重复消费。
    std::array<nautilus_impact,256> impacts{};
    const auto impact_count=fighting->read_impacts(impacts);
    unsigned player_hits=0;
    for(uint32_t i=0;i<impact_count;++i)if(impacts[i].attacker_id==fighting->snapshot().actors[0].id){
        ++player_hits;CHECK(impacts[i].target_id==beast.id&&impacts[i].damage==5);
        CHECK((impacts[i].flags&NAUTILUS_IMPACT_STAGGER)!=0&&valid_unit(impacts[i].p));
    }
    CHECK(player_hits==1&&fighting->read_impacts(impacts)==0);
    const auto after_hit=fighting->snapshot().actors[2].p;
    fighting.update(100);
    CHECK(angular(after_hit,fighting->snapshot().actors[2].p)*collision_config.radius<=config.knockback_m+.01);
    CHECK(fighting->snapshot().actors[2].mode==NAUTILUS_WINDUP);
    for(int i=0;i<8;++i)fighting.update(200);
    CHECK(fighting->snapshot().actors[0].hp<30);
    LocalGame dying(root,42);daytime(dying);combat_save.hp=1;CHECK(dying.restore_player_and_planet(combat_save,dying->capture_planet(0)));
    auto old=dying->snapshot().actors[0].id;
    CHECK(dying->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,beast.id)==0);
    for(int i=0;i<10;++i)dying.update(200);
    auto player=dying->snapshot().actors[0];
    CHECK(player.id==old&&player.hp==30&&player.attack==5);
    LocalGame trading(root,42);
    CHECK(trading->equip_item(trading->player_inventory().items.front().id)==0);
    const auto trade_action=[&](uint32_t a){CHECK(trading->submit_input(0,0,0,a)==0);trading.update(20);};
    CHECK(trading->shop().gold==20&&trading->shop().merchant_gold==1000);
    trade_action(NAUTILUS_INTERACT);trade_action(NAUTILUS_SELL_BERRY);
    CHECK(trading->shop().gold==23&&trading->snapshot().berries==0&&trading->shop().merchant_berries==21);
    trade_action(NAUTILUS_BUY_SEED);CHECK(trading->shop().gold==21&&trading->shop().seeds==1);
    trade_action(NAUTILUS_PLANT);CHECK(trading->shop().seeds==0&&trading->snapshot().bush_count==2);
    trade_action(NAUTILUS_BUY_TOOL);CHECK(trading->shop().gold==6&&trading->shop().tool_owned==1&&trading->snapshot().actors[0].attack==5);
    trade_action(NAUTILUS_EQUIP_TOOL);CHECK(trading->shop().tool_equipped==1&&trading->snapshot().actors[0].attack==9);
    trade_action(NAUTILUS_BUY_TOOL);CHECK(trading->shop().gold==6&&trading->shop().merchant_tool_stock==0);
    auto full=trading.capture_player();auto merchant=trading->capture_planet(0);
    LocalGame economy_restored(root,42);CHECK(economy_restored.restore_player_and_planet(full,merchant));
    CHECK(economy_restored->shop().gold==6&&economy_restored->snapshot().actors[0].attack==9&&economy_restored->shop().merchant_berries==21);
    // 直接采集也必须经过动作门禁：攻击期间不能借世界命令额外发放资源。
    LocalGame gathering_blocked(root,42);
    CHECK(gathering_blocked->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);gathering_blocked.update(20);
    CHECK(gathering_blocked->submit_input(0,0,0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);gathering_blocked.update(20);
    CHECK(gathering_blocked->home_state().wood==0);
    // 家园闭环：独立身份、采集冷却、制作、摆放、收回、存档。
    LocalGame estate(root,42,11,22);
    auto start=estate.capture_player();start.f={0,0,1};
    CHECK(estate.restore_player_and_planet(start,estate->capture_planet(0)));
    auto act=[&](uint32_t action){CHECK(estate->submit_input(0,0,0,action)==0);estate.update(20);};
    CHECK(estate->home_state().player_id==11&&estate->home_state().planet_id==22);
    const double day=estate->home_state().day_fraction;
    const auto bench=test_buildings::bench;
    CHECK(estate->craft_building(bench)==NAUTILUS_NEED_MATERIALS&&kits(estate,bench)==0);
    act(NAUTILUS_GATHER_WOOD);act(NAUTILUS_GATHER_WOOD);
    CHECK(estate->home_state().wood==1&&estate->resources()[0].ready>0);
    act(NAUTILUS_GATHER_STONE);CHECK(estate->home_state().stone==1);
    CHECK(estate->craft_building(bench)==NAUTILUS_CRAFTED&&estate->home_state().wood==0&&kits(estate,bench)==1);
    CHECK(estate->place_building(bench,0)==NAUTILUS_PLACED&&estate->home_state().building_count==1&&kits(estate,bench)==0);
    CHECK(estate->home_state().day_fraction>day);
    const auto data=estate.capture_player();const auto progress=estate->capture_planet(0);
    LocalGame estate_restored(root,42,11,22);
    CHECK(estate_restored.restore_player_and_planet(data,progress));
    CHECK(estate_restored->home_state().building_count==1&&estate_restored->home_state().stone==1);
    LocalGame wrong_world(root,42,11,23);CHECK(!wrong_world.restore_player_and_planet(data,progress));
    act(NAUTILUS_REMOVE_BUILDING);CHECK(estate->home_state().building_count==0&&kits(estate,bench)==1);
    CHECK(estate->place_building(bench,0)==NAUTILUS_PLACED&&estate->home_state().building_count==1&&estate->buildings()[0].id>progress.buildings[0].id);
    std::array<nautilus_event,128> events{};CHECK(game->read_events(events)>=2);
    std::cout<<"Nautilus native gameplay passed\n";
}
