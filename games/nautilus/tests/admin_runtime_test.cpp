#include "../server/admin/runtime.hpp"
#include "../server/admin/diagnostics.hpp"
#include <cstdlib>
#include <iostream>

using namespace nautilus;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    lan::Diagnostics stats;
    CHECK(stats.snapshot(0,0,0,0)["events"].size()==0);
    for(int i=1;i<=51;++i)stats.event("操作 "+std::to_string(i));
    stats.scheduled(std::chrono::steady_clock::now()-std::chrono::milliseconds(10));
    stats.collected();
    stats.rx_bytes=10;
    stats.tx_bytes=20;
    const auto monitor=stats.snapshot(1,2,3,4);
    CHECK(monitor["players"].as<int>()==1&&monitor["connections"].as<int>()==2&&monitor["instances"].as<int>()==3);
    CHECK(monitor["ticks"].as<int>()==1&&monitor["step_ms"].as<double>()>=10&&monitor["save_ms"].as<double>()==4);
    CHECK(monitor["peak_ms"].as<double>()>=monitor["step_ms"].as<double>());
    CHECK(monitor["rx_bytes"].as<int>()==10&&monitor["tx_bytes"].as<int>()==20);
    CHECK(monitor["events"].size()==50&&monitor["events"][0].Scalar().ends_with("操作 51"));
    CHECK(monitor["events"][49].Scalar().ends_with("操作 2"));
    const std::filesystem::path root=argv[1];
    auto host=std::make_unique<GameHost>(root);
    CHECK(host->create_universe(1,42)&&host->define_scene({10,SceneKind::surface,true}));
    CHECK(host->create_planet({7,42,1,true})&&host->place_planet(7,{1}));
    CHECK(host->create_instance(101,10)&&host->mount_instance(101,{1,7}));
    CHECK(host->set_spawn(1,101)&&host->define_scene({20,SceneKind::space}));
    CHECK(host->create_instance(200,20)&&host->mount_instance(200,{1}));
    const std::string key(64,'a');
    CHECK(host->create_player(11,key)&&host->create_character(91)&&host->assign_character_owner(11,91));
    auto run=[&](std::string request){
        return lan::debug_runtime(*host,YAML::Load("{"+request+"}"));
    };
    auto reject=[&](const std::string& request){
        const auto before=host->save();
        try{run(request);CHECK(false);}catch(const std::runtime_error&){}
        CHECK(host->save()==before);
    };
    CHECK(run("action: inspect")["players"].size()==0);
    reject("action: give, player: 11, definition: nautilus_berry, count: 1");
    CHECK(host->connect_player(key));
    const auto before=run("action: inspect, player: 11");
    CHECK(before["players"].size()==1&&before["character"].as<int>()==91);
    CHECK(before["inventory"].size()&&before["quests"].size()&&before["attributes"]["max_health"]);
    reject("action: health, player: 11, hp: 0");
    reject("action: remove, player: 11, entity: "+before["entity"].Scalar());
    reject("action: spawn, player: 11, definition: nautilus_player");
    reject("action: give, player: 11, definition: missing, count: 1");
    reject("action: gold, player: 11, count: -1");
    reject("action: weather, player: 11, weather: 6");
    reject("action: teleport, player: 11, x: 0, y: 0, z: 0");
    reject("action: teleport, player: 11, instance: 200, planet: 7");
    reject("action: build, player: 11, kind: 9999");
    reject("action: production, player: 11, building: 1");
    run("action: health, player: 11, hp: 10");
    run("action: gold, player: 11, count: 7");
    run("action: give, player: 11, definition: nautilus_berry, count: 3");
    run("action: give, player: 11, definition: nautilus_sword, count: 1");
    run("action: reset_quests, player: 11");
    run("action: give, player: 11, definition: nautilus_farmland, count: 1");
    run("action: give, player: 11, definition: nautilus_seed, count: 1");
    const auto building=run("action: build, player: 11, kind: 4")["building"].Scalar();
    const auto produce="action: production, player: 11, building: "+building;
    run(produce+", start: true");
    run(produce);
    reject(produce);
    CHECK(run("action: inspect")["buildings"][0]["jobs"][0]["claimable"].as<bool>());
    run("action: time, player: 11, tick: 100");
    reject("action: time, player: 11, tick: 99");
    run("action: weather, player: 11, weather: 0");
    const auto npc=run("action: spawn, player: 11, definition: nautilus_rabbit")["entity"].Scalar();
    run("action: health, player: 11, hp: 5, entity: "+npc);
    run("action: teleport, player: 11, x: 1, y: 0, z: 0");
    auto reload=[&]{
        host=GameHost::restore(root,host->save(),false);
        CHECK(host&&host->connect_player(key));
        return run("action: inspect, player: 11");
    };
    const auto after=reload();
    CHECK(after["gold"].as<uint64_t>()==before["gold"].as<uint64_t>()+7&&after["hp"].as<int>()==10);
    CHECK(after["weather"].as<int>()==0&&after["tick"].as<int>()>=100&&after["x"].as<double>()==1);
    CHECK(after["entities"].size()==before["entities"].size()+1);
    CHECK(after["buildings"][0]["building"].Scalar()==building);
    bool found=false;
    for(const auto& actor:after["entities"])if(actor["entity"].Scalar()==npc)found=actor["hp"].as<int>()==5;
    CHECK(found);
    run("action: remove, player: 11, entity: "+npc);
    reject("action: remove, player: 11, entity: "+npc);
    run("action: teleport, player: 11, instance: 200");
    run("action: teleport, player: 11, x: 12, y: -1, z: 4");
    CHECK(run("action: inspect, player: 11")["x"].as<int>()==12);
    run("action: teleport, player: 11, planet: 7");
    CHECK(reload()["entities"].size()==before["entities"].size());
}
