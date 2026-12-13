#include "nautilus/game_host.hpp"
#ifdef __linux__
#include "../server/live_rules.hpp"
#endif
#include <cstdlib>
#include <iostream>
#include <fstream>

using namespace nautilus;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

template<class F> void rejects(F update){
    try{update();}catch(const std::exception&){return;}
    CHECK(false);
}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    const auto docs=load_documents(root);
    CHECK(docs.rules.size()==11);
    auto host=GameHost::create_local(root,42,1,1,0,true);
    auto& scene=host->local_surface();
    const auto& config=scene.movement_config();
    const auto speed=config.sprint_speed;
    host->apply_section("motion.movement.sprint_speed","8.125",true);
    CHECK(config.sprint_speed==speed);
    host->apply_section("motion.movement.sprint_speed","8.125",false);
    CHECK(config.sprint_speed==8.125);
    rejects([&]{host->apply_section("motion.physics.gravity","-2",false);});
    rejects([&]{host->apply_section("motion.schema_version","9",false);});
    rejects([&]{host->apply_section("motion.movement.unknown","1",false);});
    rejects([&]{host->apply_section("world.universe.seed","99",false);});
    rejects([&]{host->apply_section("runtime.interest.near_m","1000",false);});
    rejects([&]{host->apply_section("activities.instance.public_lines","3",false);});
    rejects([&]{host->apply_rules(root,"config/../config/motion.yaml",false);});
    CHECK(config.sprint_speed==8.125);
    const auto original=scene.player_inventory();
    host->apply_section("items.inventory.defaults.bag_slots","45",false);
    CHECK(scene.player_inventory().state.bag_slots==45);
    CHECK(scene.player_inventory().items.size()==original.items.size());
    rejects([&]{host->apply_section("items.inventory.defaults.bag_slots","1",false);});
    CHECK(scene.player_inventory().state.bag_slots==45);
    host->apply_section("definitions.inventory[nautilus_berry].unit_weight_g","2",false);
    rejects([&]{host->apply_section("definitions.inventory[missing].unit_weight_g","2",false);});
    CHECK(scene.player_inventory().items.size()==original.items.size());
    host->apply_section("behavior.interaction.reach","4.25",false);
    host->apply_section("world.growth.regrow","42",false);
    host->apply_section("trade.economy.defaults.shop_reach","5.5",false);
    host->apply_section("community.organization.default_role","1",false);
    CHECK(config.reach==4.25&&config.regrow==42&&config.shop_reach==5.5);
    CHECK(host->organizations().config().default_role==1);
    rejects([&]{host->apply_section("community.organization.default_role","0",false);});
    CHECK(host->organizations().config().default_role==1);
    // 新星球使用新的生成参数，当前星球及其快照保持原有半径。
    const auto radius=scene.radius();
    host->apply_section("world.environment.radius","512",false);
    CHECK(scene.radius()==radius&&scene.movement_config().sprint_speed==8.125);
    auto restored=GameHost::restore(root,host->save());
    CHECK(restored->local_surface().radius()==radius);
#ifdef __linux__
    // 不需要传输层即可验证服务端暂存、校验、版本发布和失败回滚。
    auto authority=GameHost::create_local(root,42,2,2,0,true);
    lan::LiveRules rules(*authority,root,root/world_config_path);
    auto change=[&](const std::string& file,const std::string& field,const std::string& value,bool validate=false){
        std::ifstream in(rules.data_root()/file);
        std::string source{std::istreambuf_iterator<char>(in),{}};
        const auto node=section(YAML::Load(source),field);
        source.replace(node.Mark().pos,node.Scalar().size(),value);
        rules.apply(file,source,validate);
    };
    change("config/runtime.yaml","interest.near_m","31",true);
    CHECK(rules.revision==1&&rules.interest.near_m!=31);
    rejects([&]{rules.apply("../config/runtime.yaml","x");});
    change("config/runtime.yaml","interest.near_m","31");
    CHECK(rules.interest.near_m==31&&rules.revision==2);
    rejects([&]{change("config/runtime.yaml","interest.near_m","800");});
    CHECK(rules.interest.near_m==31&&rules.revision==2);
    CHECK(load_section(rules.data_root(),"runtime.interest.near_m").as<double>()==31);
    change("config/motion.yaml","movement.sprint_speed","6.5");
    CHECK(authority->local_surface().movement_config().sprint_speed==6.5);
    rejects([&]{change("config/motion.yaml","movement.sprint_speed","-1");});
    CHECK(rules.revision==3&&authority->local_surface().movement_config().sprint_speed==6.5);
    unsigned changed=0;
    rules.updates(2,[&](const auto& name,const auto& hex){
        CHECK(name=="config/motion.yaml"&&!hex.empty());
        ++changed;
    });
    CHECK(changed==1);
    // 服务端以原始文件为基准下发规则，抽象父模板更新必须重算所有后代。
    const auto path="config/definitions/actors/monsters.yaml";
    change(path,"definitions[wildlife_base].attributes.max_health","25");
    CHECK(rules.revision==4);
    CHECK(load_section(rules.data_root(),"progression.character[nautilus_rabbit].attributes.max_health").as<int>()==25);
    rejects([&]{change(path,"definitions[wildlife_base].attributes.max_health","-1");});
    CHECK(rules.revision==4);
    CHECK(load_section(rules.data_root(),"progression.character[nautilus_beast].attributes.max_health").as<int>()==25);
#endif
}
