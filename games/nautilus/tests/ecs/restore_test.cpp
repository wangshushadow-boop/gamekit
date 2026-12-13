#include "../character_checks.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <iostream>

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

using namespace nautilus;

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    auto host=GameHost::create_local(root,42,11,22,1,true);
    const auto binding=host->online_players().at(11);
    const auto address=binding.address;
    CHECK(host->create_character(91)&&host->place_character(91,address));
    const auto drop=host->spawn_drop(address,{"nautilus_wood",2,SurfacePose{}});
    CHECK(drop);
    bool committed=false;
    CHECK(host->transact_asset(binding,1,1,"create",asset::Organization{1,0,0},committed)==NAUTILUS_OK&&committed);
    const auto player=host->capture_character(11),resident=host->capture_character(91);
    CHECK(!player.stacks.empty()&&!resident.stacks.empty());
    const auto saved=host->save();

    // 与宿主切换使用同一发布点，任一候选失败都必须保留原会话和资产。
    auto rejects=[&](auto corrupt){
        auto candidate=YAML::Load(saved);
        corrupt(candidate);
        try{host=GameHost::restore(root,YAML::Dump(candidate),false);}
        catch(const std::exception&){
            CHECK(host->online_players().at(11)==binding&&host->save()==saved);
            CHECK(host->replay_asset(binding,1,address,"create")==NAUTILUS_OK);
            return true;
        }
        return false;
    };
    CHECK(rejects([&](YAML::Node n){n["drops"][0]["entity_id"]=resident.entity_id;}));
    CHECK(rejects([&](YAML::Node n){n["characters"][1]["stacks"][0]["item_id"]=player.stacks[0].item_id;}));
    CHECK(rejects([](YAML::Node n){n["relationships"]["character_locations"][1]["character_id"]=11;}));
    CHECK(rejects([](YAML::Node n){n["asset_transactions"][0]["instance_id"]=999999;}));
    CHECK(rejects([](YAML::Node n){n["local_selection"]["character_id"]=91;}));
    CHECK(rejects([](YAML::Node n){
        for(auto p:n["planets"])if(p["planet_id"].as<uint64_t>()==22)p["abandoned"]=true;
    }));

    // 服务端恢复不自动取得本地控制权。原驻留者和掉落物应已能按实体编号查询。
    host=GameHost::restore(root,saved,false);
    CHECK(!host->has_local_view()&&host->online_players().empty());
    const auto& cells=host->instance_view(address.instance_id).cells();
    CHECK(cells.find(resident.entity_id).value().layer==Layer::actor);
    CHECK(cells.find(drop).value().layer==Layer::drop);
    CHECK(host->entity(resident.entity_id)==(EntityRecord{EntityKind::character,address.instance_id}));
    CHECK(host->entity(drop)==(EntityRecord{EntityKind::drop,address.instance_id}));
    CHECK(!cells.find(player.entity_id)&&host->entity(player.entity_id)->instance_id==0);
    const auto resumed=host->attach_player(11,11,address);
    CHECK(resumed&&resumed->generation>binding.generation&&cells.find(player.entity_id));
    CHECK(host->transact_asset(*resumed,1,1,"create",asset::Organization{1,0,0},committed)==NAUTILUS_OK&&!committed);
    CHECK(host->asset_receipt(11)->id==1&&host->organizations().contains(11));
    test::same_assets(player,host->capture_character(11));
    test::same_assets(resident,host->capture_character(91));
}
