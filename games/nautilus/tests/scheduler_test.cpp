#include "local_game.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
static void check_ai_schedule(const std::filesystem::path& root){
    const auto config=load_performance_config(root);
    const SystemScheduler scheduler(config);
    for(auto hz:{config.decision_hz,config.perception_hz}){
        for(uint64_t i=1;i<=simulation_hz;++i){
            uint32_t per_actor=0,per_step=0;
            for(uint64_t j=1;j<=simulation_hz;++j){
                per_actor+=scheduler.due(j,i,hz);
                per_step+=scheduler.due(i,j,hz);
            }
            CHECK(per_actor==hz&&per_step==hz);
        }
    }
    // 实体 1 在第 4、9 步到期。预算跳过第 9 步，下一次只补一次。
    CHECK(scheduler.due(4,1,10));
    CHECK(!scheduler.due(8,1,10,4)&&!scheduler.due(10,1,10));
    CHECK(scheduler.due(10,1,10,4)&&!scheduler.due(11,1,10,10));
    CHECK(!scheduler.due(14,1,10,14));

    PlanetGeneration generation;
    generation.actors="[{definition_id: nautilus_rabbit, x_m: -6, z_m: -3}]";
    LocalGame game(root,42,1,1,1,generation);
    game->set_profiling(true);
    game.set_time(12345);
    // 首次生成需要立即选目标，随后按实例实际步错峰，与环境时间无关。
    CHECK(game.update(simulation_step_ms)==1);
    CHECK(game->performance().ai_decisions==1&&game->performance().ai_perceptions==1);
    const auto rabbit=game->snapshot().actors.at(1).id;
    for(uint64_t tick=2;tick<=simulation_hz+1;++tick){
        CHECK(game.update(simulation_step_ms)==1);
        const auto p=game->performance();
        CHECK(p.ai_decisions==scheduler.due(tick,rabbit,config.decision_hz));
        CHECK(p.ai_perceptions==scheduler.due(tick,rabbit,config.perception_hz));
    }
    CHECK(!game.update(7));
    game.apply_section("runtime.simulation.staggered_ai","false",false);
    const auto reject=[&](const char* path,const char* value){
        try{game.apply_section(path,value,false);}catch(const std::exception&){return;}
        CHECK(false);
    };
    reject("runtime.simulation.decision_hz","0");
    reject("runtime.simulation.perception_hz","3");
    reject("runtime.simulation.perception_hz","25");
    CHECK(game.update(4*simulation_step_ms-7)==4);
    CHECK(game->performance().ai_decisions==4&&game->performance().ai_perceptions==4);
}

static void check_local_clock(const std::filesystem::path& root){
    auto host=GameHost::create_local(root,42,1,1,1);
    auto& scene=host->local_surface();
    scene.set_profiling(true);
    CHECK(!host->update(7)&&scene.performance().backlog_ms==7);
    const auto binding=host->online_players().at(1);
    CHECK(host->post_motion(binding,1,input::Move{{1,0,0},{},0,0,0,1,true}));
    for(double invalid:{-1.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
        CHECK(!host->update(invalid)&&scene.performance().backlog_ms==7);
        CHECK(!scene.movement_ack(binding.session)&&!scene.tick()&&!host->state().tick);
    }
    // 有效帧可先确认连续输入，实际运动和 AI 仍须等到本实例凑足一步。
    CHECK(!host->update(3)&&scene.movement_ack(binding.session)==1);
    CHECK(!scene.tick()&&!scene.performance().ai_decisions);
    host->pause_local();
    CHECK(!host->update(10)&&scene.performance().backlog_ms==10);
    CHECK(host->update(10)==1&&scene.tick()==1&&host->state().tick==1);
    const auto p=scene.performance();
    CHECK(p.steps==1&&p.spatial_queries>0&&p.spatial_candidates<=p.spatial_full_candidates);
    CHECK(p.obstacle_rebuilds==0);
    CHECK(host->submit_input(0,0,0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
    CHECK(!host->update(7)&&host->update(1000)==catch_up_steps);
    CHECK(scene.performance().dropped_ms==1007-catch_up_steps*simulation_step_ms);
    CHECK(!scene.performance().backlog_ms&&scene.tick()==1+catch_up_steps);
    const auto delta=YAML::Load(host->save_delta(0,true));
    CHECK(delta["asset_transactions"].size()>0);
    for(const auto& receipt:delta["asset_transactions"])CHECK(receipt["tick"].as<uint64_t>()==host->state().tick);
    CHECK(!host->update(19));
    auto restored=GameHost::restore(root,host->save());
    CHECK(restored->state().tick==host->state().tick&&!restored->local_surface().tick());
    CHECK(!restored->update(1)&&!restored->local_surface().tick());
    CHECK(restored->update(19)==1&&restored->local_surface().tick()==1);
}

static void check_host_clock(const std::filesystem::path& root){
    GameHost host(root);
    const auto universe=host.universe_id();
    CHECK(host.create_universe(universe,42)&&host.define_scene({1,SceneKind::space}));
    CHECK(host.create_instance(1,1)&&host.mount_instance(1,{universe,0}));
    CHECK(host.set_instance_activity(1,InstanceActivity::always));
    host.start_host(root,nullptr,nullptr,1);
    CHECK(host.schedule_host()==1);
    // 收回写权限前，即使工作线程已经完成，宿主也不能替该实例补帧。
    CHECK(host.schedule_host()==0&&host.schedule_host()==0);
    CHECK(host.collect_host(true).size()==1);
    CHECK(host.state().tick==3&&host.instance_view(1).tick()==1);
    CHECK(host.schedule_host()==1&&host.collect_host(true).size()==1);
    CHECK(host.state().tick==4&&host.instance_view(1).tick()==2);
}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    check_ai_schedule(root);
    check_local_clock(root);
    check_host_clock(root);
    const auto climate=load_planet_types(root).at(1).climate;
    WeatherSchedule schedule(climate,42,1);
    for(uint64_t t=0;t<500000;t+=997){
        const auto a=schedule.at(t),b=weather_at(climate,42,1,t);
        CHECK(a.state.type==b.state.type&&a.state.day_fraction==b.state.day_fraction&&a.plant_growth_multiplier==b.plant_growth_multiplier);
    }
    return 0;
}
