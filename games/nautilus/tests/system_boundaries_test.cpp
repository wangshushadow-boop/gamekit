#include "nautilus/surface/motion_state.hpp"
// 不包含 nautilus_game.hpp：独立空间与运动系统可直接构造和测试。
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/ecs/systems/spatial_system.hpp"
#include "nautilus/ecs/systems/movement_system.hpp"
#include "nautilus/ecs/systems/action_system.hpp"
#include "nautilus/surface/combat_executor.hpp"
#include "nautilus/ecs/systems/npc_system.hpp"
#include "nautilus/ecs/systems/actor_lifecycle_system.hpp"
#include "nautilus/ecs/world/actor_changes.hpp"
#include "nautilus/ecs/systems/environment_system.hpp"
#include "nautilus/core/session_events.hpp"
#include <cstdlib>
#include <iostream>
#include <cmath>
#include "nautilus/rules/character_config.hpp"
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_game_config(root);
    SystemScheduler scheduler;Profiler profiler;
    SceneIndex cells(SphericalSpace{config.radius},scheduler.config().cell_m);
    SpatialSystem spatial(config,scheduler,profiler,cells);
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(1)));
    CHECK(actors.append(ActorRuntime(2,{ControllerKind::ai})));
    actors[0].ensure_input();actors[0].ensure_ability();CHECK(actors.acquire(actors[0].id,1,1));
    actors[1].pose=place(20,0,config.radius);
    const std::vector<nautilus_bush> bushes{{actors[1].pose.p,0,3}};
    spatial.rebuild(actors,bushes,{});
    CHECK(spatial.actors_near(actors[0].pose.p,1,2)==std::vector<size_t>{0});
    CHECK(spatial.bushes_near(actors[1].pose.p,1,1)==std::vector<size_t>{0});
    spatial.refresh_obstacles({}, {}, {});
    const auto previous=actors[0].pose.p;
    CHECK(spatial.move_pose(actors[0].pose,1,config.player_radius_m,false));
    spatial.update_actor(actors,actors[0]);
    CHECK(std::abs(spatial.distance(previous,actors[0].pose.p)-1)<1e-6);
    surface_vertical_speed(actors[0])=config.jump_speed;
    spatial.move_vertical(actors[0],.02);
    CHECK(surface_height(actors[0])>0);
    // 错误的命令不得驱动其他实例；实际角色移动后索引必须同步。
    Planet planet(load_planet_types(root).at(1),42,config.radius);
    gamekit::character::CharacterManager characters;
    MovementSystem movement(config,spatial,actors,characters,planet);
    // 住宅中心是平地，沿门前台阶走向住宅是上坡，倒退是下坡。
    Pose floor{},stairs{};
    advance(floor,6./config.radius);
    advance(stairs,2.7/config.radius);
    CHECK(std::abs(movement.ground_speed(floor,5.)-5.)<1e-6);
    CHECK(movement.ground_speed(stairs,0.)==0.);
    const auto uphill=movement.ground_speed(stairs,5.);
    const auto downhill=-movement.ground_speed(stairs,-5.);
    CHECK(uphill>0&&uphill<5.&&downhill>5.);
    auto weightless=config;weightless.gravity=0.;
    MovementSystem no_gravity(weightless,spatial,actors,characters,planet);
    const auto projected=no_gravity.ground_speed(stairs,5.);
    CHECK(uphill<projected&&projected<5.);
    CHECK(std::abs(no_gravity.ground_speed(stairs,-5.)+projected)<1e-6);
    // 动作位移走同一个入口：上台阶缩短距离，空中保持绝对高度。
    auto& jumper=actors[0];
    const auto saved_pose=jumper.pose;
    const double saved_height=surface_height(jumper),saved_speed=surface_vertical_speed(jumper);
    jumper.pose=stairs;surface_height(jumper)=1.;surface_vertical_speed(jumper)=-1.;sync_surface_motion(jumper);
    // 轻量与受控角色均通过同一物理提交端口；控制组件的存在不影响垂直运动积分。
    ActorChanges components(actors);
    components.remove_input(jumper.id);
    components.remove_ability(jumper.id);
    CHECK(components.flush());
    const auto reference=movement.simulation_port();
    const auto move=[&](ActorRuntime& a,double meters){
        const auto delta=scale(a.pose.f,movement.ground_speed(a.pose,meters/.02)*.02);
        return reference.submit(reference.user,a,{delta,false},.02)==MotionResult::moved;
    };
    CHECK(move(jumper,.1));
    CHECK(std::abs(spatial.distance(stairs.p,jumper.pose.p)-uphill*.02)<1e-6);
    CHECK(surface_height(jumper)<1.&&std::abs(surface_vertical_speed(jumper)+1.+config.gravity*.02)<1e-6);
    CHECK(std::abs(surface_height(jumper)+planet.height(jumper.pose.p)-1.-planet.height(stairs.p)+.02+.5*config.gravity*.02*.02)<1e-6);
    CHECK(move(jumper,-.1));
    CHECK(surface_height(jumper)<1.);
    jumper.pose=stairs;surface_height(jumper)=.001;sync_surface_motion(jumper);
    CHECK(move(jumper,.1));
    CHECK(surface_height(jumper)==0&&surface_vertical_speed(jumper)==0);
    components.add_input(jumper.id);
    components.add_ability(jumper.id);
    CHECK(components.flush());
    jumper.pose=saved_pose;surface_height(jumper)=saved_height;surface_vertical_speed(jumper)=saved_speed;sync_surface_motion(jumper);
    spatial.update_actor(actors,jumper);
    turn(stairs,std::numbers::pi/2);
    CHECK(std::abs(movement.ground_speed(stairs,5.)-5.)<1e-6);
    const auto p=actors[1].pose.p;
    ActorRuntime absent;
    CHECK(reference.submit(reference.user,absent,{{.1,0,0},false},.02)==MotionResult::rejected);
    CHECK(dot(p,actors[1].pose.p)>.999999);
    CHECK(move(actors[1],.1));
    CHECK(spatial.distance(p,actors[1].pose.p)>.09);
    // 独立动作系统：实际模板、库存、角色属性与动作规则均通过公开接口装配。
    auto definitions=load_actor_definitions(root);
    for(auto& [id,definition]:definitions)
        CHECK(characters.register_template(std::move(definition.stats))==gamekit::character::CharacterError::none);
    SceneEntities entities;
    const auto player=entities.spawn(EntityKind::npc),beast=entities.spawn(EntityKind::monster);
    CHECK(characters.create(player,"nautilus_player")==gamekit::character::CharacterError::none);
    CHECK(characters.create(beast,"nautilus_beast","raiders")==gamekit::character::CharacterError::none);
    ActorWorld combat_actors;
    CHECK(combat_actors.append(ActorRuntime(player)));
    CHECK(combat_actors.append(ActorRuntime(beast,{ControllerKind::ai})));
    combat_actors[0].ensure_input();combat_actors[0].ensure_ability();CHECK(combat_actors.acquire(combat_actors[0].id,1,1));

    for(auto& actor:combat_actors)sync_surface_motion(actor);
    combat_actors[0].profile=definitions.at("nautilus_player").profile;
    combat_actors[0].profile.role=EntityKind::npc;
    combat_actors[1].profile=definitions.at("nautilus_beast").profile;combat_actors[1].pose=place(0,-1,config.radius);
    combat_actors[0].pose.f=toward(combat_actors[0].pose.p,combat_actors[1].pose.p);
    InventorySystem inventory(characters,config);
    inventory.load_templates(root);CHECK(inventory.create_actor_bags(player,config.bag_count));
    CHECK(inventory.give(player,"nautilus_sword",1)==gamekit::inventory::InventoryError::none);
    bool changed=false;CHECK(inventory.equip_definition(player,NAUTILUS_GEAR_SWORD,changed)&&changed);
    AbilitySystem abilities;abilities.load(root);
    WeaponSystem weapons;weapons.load(root,abilities);
    CombatSystem rules(42);rules.load_rules(root);
    SceneIndex combat_cells(SphericalSpace{config.radius},scheduler.config().cell_m);
    SpatialSystem combat_spatial(config,scheduler,profiler,combat_cells);combat_spatial.rebuild(combat_actors,{},{});
    ActionEffects effects{nullptr,nullptr,
        [](void*,const ActorCommand&){},[](void*,uint32_t){}};
    ActionSystem actions(config,combat_actors,characters,inventory,weapons,abilities,
        load_action_policies(root),load_status_rules(root),effects,surface_spatial_rules(config.radius));
    std::vector<nautilus_resource> resources;
    const std::vector<nautilus_scenery> scenery;
    const std::vector<nautilus_building> buildings;
    const uint64_t tick=1;
    MovementSystem combat_motion(config,combat_spatial,combat_actors,characters,planet);
    // 双向大步移动不能穿过对方，贴身后仍能退开。
    const auto physical=combat_motion.simulation_port();
    const auto move_test=[&](ActorRuntime& a,double meters,bool slide){
        const auto delta=scale(a.pose.f,combat_motion.ground_speed(a.pose,meters/.02)*.02);
        return physical.submit(physical.user,a,{delta,slide},.02)==MotionResult::moved;
    };
    for(size_t i:{0u,1u}){
        auto& mover=combat_actors[i];
        const auto saved=mover.pose;
        mover.pose.f=toward(saved.p,combat_actors[1-i].pose.p);
        CHECK(!move_test(mover,3,false));
        CHECK(combat_spatial.distance(saved.p,mover.pose.p)<.25);
        const auto contact=mover.pose;
        turn(mover.pose,1.57);
        CHECK(move_test(mover,.5,true));
        CHECK(combat_spatial.distance(contact.p,mover.pose.p)>.45);
        mover.pose=contact;
        CHECK(move_test(mover,-.5,false));
        mover.pose=saved;
        combat_spatial.update_actor(combat_actors,mover);
    }
    CombatEffects battle_effects{nullptr,[](void*,size_t){},[](void*,size_t,size_t){},[](void*,uint32_t){},
        [](void*,const nautilus::ActorRuntime&,nautilus::EntityId){}};
    SurfaceCombatExecutor battle(config,combat_actors,characters,inventory,weapons,abilities,combat_spatial,combat_motion,actions,rules,
        planet,resources,scenery,buildings,tick,battle_effects,entities);
    actions.set_world_query(battle.world_query());
    // 资源重排后仍指向相同编号。目标离场后查询不得退回旧下标。
    const auto query=battle.world_query();
    const auto pos=place(0,-.8,config.radius).p;
    resources={{pos,0,NAUTILUS_WOOD,0,max_entity_id},{pos,0,NAUTILUS_STONE,0,max_entity_id-1}};
    for(int pass=0;pass<2;++pass){
        combat_spatial.rebuild(combat_actors,{},resources);
        const auto id=nearest_gather_resource(combat_actors[0],config,query,NAUTILUS_WOOD,true,surface_spatial_rules(config.radius));
        CHECK(id==max_entity_id&&query.resource(query.user,*id)->kind==NAUTILUS_WOOD);
        CHECK(nearest_gather_resource(combat_actors[0],config,query,{},true,surface_spatial_rules(config.radius))==max_entity_id-1);
        std::swap(resources[0],resources[1]);
    }
    resources.clear();
    combat_spatial.rebuild(combat_actors,{},{});
    CHECK(!query.resource(query.user,max_entity_id));
    combat_actors[0].control->actions_.push_back({NAUTILUS_PRIMARY_ACTION,beast,{},player});
    actions.process_action_requests(combat_actors[0],.02);
    CHECK(actions.attack_remaining(combat_actors[0])>0);
    CHECK(actions.attack_state(combat_actors[0]).gear==NAUTILUS_GEAR_SWORD+1);
    CHECK(actions.melee_target_index(combat_actors[0])==1);
    actions.cancel_attack(combat_actors[0]);
    CHECK(actions.attack_remaining(combat_actors[0])==0);
    // 新领域系统同样不依赖 Game；快捷栏绑定的是现有装备实例。
    EconomySystem economy;
    PlayerAssetsSystem assets(config,combat_actors,characters,inventory,economy,actions,weapons,abilities);
    const auto held=inventory.worn_item_for(player,0);
    CHECK(held&&assets.bind_quickslot_item(combat_actors[0],0,held)==NAUTILUS_OK);
    CHECK(assets.swap_quickslots(combat_actors[0],0,1)==NAUTILUS_OK);
    CHECK(assets.instance_quickbar(combat_actors[0]).slots[1]==held&&assets.instance_quickbar(combat_actors[0]).slots[0]==0);
    WorldSystem world(config,scheduler,combat_spatial,planet,combat_actors,assets,{},entities);
    world.initialize();world.rebuild_spatial();world.refresh_obstacles();
    CHECK(world.resources().size()==NAUTILUS_GENERATED_RESOURCES&&!world.bushes().empty());
    PlanetProgress progress;world.capture(progress);
    CHECK(world.validate_progress(progress));
    progress.resource_ready[0]=config.resource_regrow_s;
    progress.bushes.front().ready=config.regrow;
    CHECK(world.restore_progress(progress));
    CHECK(world.resources()[0].ready==config.resource_regrow_s);
    world.advance_cooldowns(.02,0);
    CHECK(world.bushes().front().ready==config.regrow);
    CHECK(std::abs(world.resources()[0].ready-std::max(0.,config.resource_regrow_s-.02))<1e-9);
    world.advance_cooldowns(.02,2);
    CHECK(std::abs(world.bushes().front().ready-std::max(0.,config.regrow-.04))<1e-9);
    progress.bushes.clear();CHECK(!world.validate_progress(progress));
    NpcSystem npc;npc.load_rules(root);
    NpcEffects npc_effects{&actions,nullptr,
        [](void* u,const AbilityRequest& request){return bool(static_cast<ActionSystem*>(u)->request_ability(request));}};
    npc.prepare({NAUTILUS_PRIMARY_ACTION,player,{},beast},npc_effects);
    CHECK(combat_actors[1].presentation_mode()==NAUTILUS_WINDUP&&combat_actors[1].action.innate_target==player);
    ActorLifecycleSystem lifecycle(config,planet,combat_actors,characters,inventory,battle,combat_spatial,world);
    const auto old_id=combat_actors[1].id;
    CHECK(combat_actors[1].ai.pursuit.sight.observe(player,{},0));
    combat_actors[1].ai.player_visible=true;
    combat_actors[1].attack_motion.remaining_m=3;
    // 同一实体在多个系统请求重生时，仅在步末切换一次身份及空间索引。
    ActorRespawns respawns(combat_actors);
    combat_actors.each([&](const ActorRuntime& actor){
        if(actor.id==old_id){respawns.request(old_id);respawns.request(old_id);}
    });
    CHECK(combat_actors[1].id==old_id&&combat_cells.find(old_id));
    unsigned replacements=0;
    CHECK(respawns.flush([&](ActorId id){++replacements;lifecycle.respawn(id);}));
    CHECK(replacements==1);
    CHECK(!combat_actors[1].action.state.body().active()&&!combat_actors[1].action.innate_target);
    CHECK(!combat_actors[1].ai.pursuit.sight.target()&&!combat_actors[1].ai.player_visible);
    CHECK(!combat_actors[1].attack_motion.approaching());
    CHECK(!combat_cells.find(old_id)&&combat_cells.find(combat_actors[1].id));
    CHECK(!combat_cells.find(SceneLayers::anchor|old_id));
    CHECK(combat_cells.payload(SceneLayers::anchor|combat_actors[1].id,Layer::nest)==1);
    CHECK(combat_actors[1].id!=old_id&&!combat_actors.index_of(old_id));
    CHECK(combat_actors[1].behavior.mode==NAUTILUS_IDLE&&combat_actors.index_of(combat_actors[1].id)==1);
    CHECK(inventory.worn_item_for(player,0)==held&&assets.instance_quickbar(combat_actors[0]).slots[1]==held);
    EnvironmentSystem environment(load_planet_types(root).at(1).climate,42,1,scheduler);
    environment.set_time(123);
    const auto expected=weather_at(load_planet_types(root).at(1).climate,42,1,123);
    CHECK(environment.tick()==123&&environment.frame().state.type==expected.state.type);
    CHECK(std::abs(environment.frame().plant_growth_multiplier-expected.plant_growth_multiplier)<1e-9);
    // 连续两次感知之间调整果丛数组，移除旧目标，并让玩家跨出跟随与远景范围。
    auto& rabbit=combat_actors[1];
    rabbit.profile=definitions.at("nautilus_rabbit").profile;rabbit.spawn.companion=true;CHECK(combat_actors.assign(rabbit.id,ControllerKind::ai));
    rabbit.pose=rabbit.spawn.nest=Pose{};
    auto& observer=combat_actors[0];
    observer.pose=place(0,-1,config.radius);
    std::vector<nautilus_bush> food{{pos,0,max_entity_id},{place(0,-2,config.radius).p,1,max_entity_id-1}};
    SignificanceSystem significance;
    WeatherFrame daytime{};daytime.state.day_fraction=.5;
    NpcStep context{combat_actors,characters,config,scheduler,significance,actions.status_rules(),
        combat_spatial,combat_motion,profiler,food,daytime,1,1,0,{}};
    const auto perceive=[&]{
        combat_spatial.rebuild(combat_actors,food,{});
        combat_spatial.refresh_obstacles({},{},{});
        npc.collect_lightweight_intents(context,.02);
    };
    perceive();
    CHECK(rabbit.ai.food==max_entity_id&&rabbit.ai.follow==observer.id);
    std::swap(food[0],food[1]);perceive();
    CHECK(rabbit.ai.food==max_entity_id);
    food[1].id=max_entity_id-2;
    observer.pose=place(0,-100,config.radius);
    rabbit.schedule.last_perception_tick=1;context.tick=2;
    perceive();
    CHECK(rabbit.schedule.simulation_lod==2);
    observer.pose=place(0,-1,config.radius);perceive();
    CHECK(rabbit.schedule.simulation_lod==0&&rabbit.ai.food==max_entity_id-2);
    SessionEvents messages;
    for(uint64_t i=0;i<130;++i)messages.publish(i,NAUTILUS_COLLECTED);
    std::array<nautilus_event,128> events{};
    CHECK(messages.read(events)==128&&events.front().tick==2&&events.back().tick==129);
    CHECK(messages.message()==NAUTILUS_COLLECTED&&messages.read(events)==0);
    return 0;
}
