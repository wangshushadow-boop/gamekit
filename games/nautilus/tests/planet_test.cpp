#include "local_game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <random>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace {
namespace fs=std::filesystem;
template<class F> void rejects(F test){
    try{test();}catch(const std::exception&){return;}
    CHECK(false);
}
void save_yaml(const fs::path& path,const YAML::Node& doc){
    std::ofstream out(path);
    out<<doc;
    CHECK(out.good());
}
void check_definitions(const fs::path& root){
    // 临时配置只增加一条生态与一条星球类型。非连续 ID 刻意与外观编号、星球实例号不同。
    const auto fixture=fs::temp_directory_path()/("nautilus_planets_"+std::to_string(std::random_device{}()));
    CHECK(fs::create_directory(fixture));
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    const auto folder=fixture/"config/definitions/planets";
    const auto ecosystem_path=folder/"ecosystems.yaml",types_path=folder/"types.yaml";
    auto ecosystems=YAML::LoadFile(ecosystem_path.string());
    ecosystems["definitions"].push_back(YAML::Load("{id: quarry, extends: taiga, wood_nodes: 2}"));
    save_yaml(ecosystem_path,ecosystems);
    auto types=YAML::LoadFile(types_path.string());
    auto rows=types["definitions"];
    const auto spawn_path=fixture/"config/definitions/spawns/spawns.yaml";
    auto spawns=YAML::LoadFile(spawn_path.string());
    spawns["definitions"].push_back(YAML::Load("{id: isolated, actors: []}"));
    save_yaml(spawn_path,spawns);
    rows.push_back(YAML::Load("{id: 701, extends: 1, style: 2, climate: snow, ecosystem: quarry, spawns: isolated, weight: 80}"));
    save_yaml(types_path,types);
    const auto world_path=fixture/"config/world.yaml";
    auto world=YAML::LoadFile(world_path.string());
    world["universe"]["home_type_id"]=701;
    save_yaml(world_path,world);
    auto host=GameHost::create_local(fixture,42,11,22,0);
    const auto catalog=host->planets();
    const auto home=host->local_surface().planet_state();
    CHECK(home.planet_type_id==701&&home.style==2&&host->directory().owner(22)==11);
    CHECK(host->local_surface().actor_count()==1);
    auto wood=[](const SurfaceScene& scene){
        const auto resources=scene.resources();
        return std::count_if(resources.begin(),resources.end(),[](const auto& row){return row.kind==NAUTILUS_WOOD;});
    };
    CHECK(wood(host->local_surface())==2);
    const auto scenery=host->local_surface().scenery();
    CHECK(std::any_of(scenery.begin(),scenery.end(),[](const auto& tree){return tree.kind==NAUTILUS_SCENERY_PINE;}));
    const auto terrain=host->local_surface().terrain();
    const Planet forest(load_planet_types(root).at(1),42,host->local_surface().radius());
    for(size_t i=0;i<terrain.size();++i)CHECK(terrain[i].height_m==forest.samples()[i].height_m);
    // 调换行序，保留同样的宇宙种子和 ID，星球目录应逐项相同。
    YAML::Node reversed(YAML::NodeType::Sequence);
    for(size_t i=rows.size();i>0;--i)reversed.push_back(rows[i-1]);
    types["definitions"]=reversed;
    save_yaml(types_path,types);
    auto other=GameHost::create_local(fixture,42,11,22,0);
    const auto reordered=other->planets();
    CHECK(catalog.size()==reordered.size());
    uint64_t target=0;
    for(size_t i=0;i<catalog.size();++i){
        const auto& a=catalog[i].data;
        const auto& b=reordered[i].data;
        CHECK(a.planet_id==b.planet_id&&a.planet_type_id==b.planet_type_id&&a.seed==b.seed&&a.style==b.style);
        if(a.planet_type_id==701&&a.status==NAUTILUS_UNCLAIMED)target=a.planet_id;
    }
    CHECK(target&&!host->create_planet({123,42,999}));
    rejects([&]{host->apply_section("definitions.types[701].terrain","missing",false);});
    rejects([&]{host->apply_section("definitions.types[701].spawns","missing",false);});
    rejects([&]{host->apply_section("definitions.spawns[isolated].actors","[{definition_id: missing, count: 1}]",false);});
    host->apply_section("definitions.spawns[isolated].actors","[{definition_id: shell_guardian, count: 1}]",false);
    CHECK(host->local_surface().actor_count()==1);
    rejects([&]{host->apply_section("definitions.ecosystems[quarry].wood_nodes","15",false);});
    rejects([&]{host->apply_section("definitions.types[701].weight","-1",false);});
    host->apply_section("definitions.ecosystems[quarry].wood_nodes","12",false);
    host->apply_section("definitions.types[701].terrain","ocean",false);
    CHECK(wood(host->local_surface())==2);
    // 气候组合实时生效，目录与正在运行的地表使用同一模拟时钟。
    host->apply_section("definitions.types[701].climate","forest",false);
    host->apply_section("definitions.climates[forest].day_length_s","300",false);
    host->update(200);
    nautilus_weather_state weather{};
    CHECK(host->get_weather(22,weather));
    auto climate=load_planet_types(root).at(1).climate;
    climate.day_length_s=300;
    const auto expected=weather_at(climate,42,22,host->state().tick).state;
    CHECK(weather.day_fraction==expected.day_fraction&&weather.temperature_c==expected.temperature_c);
    CHECK(host->local_surface().home_state().day_fraction==expected.day_fraction);
    CHECK(host->travel(target,NAUTILUS_VISIT)==NAUTILUS_OK&&wood(host->local_surface())==12);
    CHECK(host->local_surface().actor_count()==2);
    const auto saved=host->save();
    auto restored=GameHost::restore(fixture,saved);
    CHECK(restored->local_surface().planet_state().planet_type_id==701&&wood(restored->local_surface())==12);
    CHECK(restored->travel(22,NAUTILUS_VISIT)==NAUTILUS_OK&&wood(restored->local_surface())==2);
    CHECK(restored->directory().owner(22)==11&&restored->state().home_planet_id==22);
    auto invalid=YAML::Load(saved);
    invalid["planets"][0]["planet_type_id"]=999;
    rejects([&]{GameHost::restore(fixture,YAML::Dump(invalid));});
    fs::remove_all(fixture);
}
}
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    check_definitions(root);
    for(const auto& [id,type]:load_planet_types(root)){
        LocalGame a(root,42,11,22,id),b(root,42,11,22,id),different(root,43,11,22,id);
        const auto terrain=a->terrain(),same=b->terrain(),other=different->terrain();
        CHECK(terrain.size()==NAUTILUS_TERRAIN_WIDTH*NAUTILUS_TERRAIN_HEIGHT);
        bool changed=false,river=false,water=false,mountain=false;
        for(std::size_t i=0;i<terrain.size();++i){
            CHECK(terrain[i].height_m==same[i].height_m&&terrain[i].surface==same[i].surface);
            CHECK(std::isfinite(terrain[i].height_m));
            changed|=terrain[i].height_m!=other[i].height_m||terrain[i].surface!=other[i].surface;
            river|=terrain[i].surface==NAUTILUS_RIVER;water|=terrain[i].surface==NAUTILUS_WATER;
            mountain|=terrain[i].height_m>0.5;
        }
        CHECK(changed&&river&&water&&mountain);
        CHECK(a->resources().size()==16&&a->planet_state().planet_type_id==id&&a->planet_state().style==type.style&&a->planet_state().seed==42);
        for(std::size_t i=0;i<a->resources().size();++i){
            CHECK(valid_unit(a->resources()[i].p));
            CHECK(angular(a->resources()[i].p,b->resources()[i].p)<1e-6);
            CHECK(a->resources()[i].kind==b->resources()[i].kind);
        }
        CHECK(angular(a->resources()[0].p,different->resources()[0].p)>1e-7);
        // 每种星球均可在出生区采集，且记录发现图鉴。
        CHECK(a->submit_input(0,0,0,NAUTILUS_GATHER_WOOD)==0);a.update(20);
        CHECK(a->home_state().wood==1&&(a->planet_state().collection_mask&NAUTILUS_FOUND_WOOD));
        const auto player=a.capture_player();const auto world=a->capture_planet(1);
        CHECK(b.restore_player_and_planet(player,world));
        CHECK(b->resources()[0].ready==a->resources()[0].ready&&b->planet_state().collection_mask==a->planet_state().collection_mask);
        auto bad=world;bad.resource_ready[0]=-1;LocalGame rejected(root,42,11,22,id);
        CHECK(!rejected.restore_player_and_planet(player,bad));
    }
    bool rejected=false;try{LocalGame invalid(root,42,11,22,0);}catch(const std::exception&){rejected=true;}CHECK(rejected);
    std::cout<<"星球类型、地形资源、确定性生成和持久化通过\n";
}
