#include "../server/world_store.hpp"
#include "nautilus/world_services.hpp"
#include <stdexcept>
#include <unistd.h>

using namespace nautilus;
namespace fs=std::filesystem;

namespace {
struct Scratch {
    fs::path directory=fs::temp_directory_path()/("nautilus-store-"+std::to_string(getpid()));
    Scratch(){
        if(!fs::create_directory(directory))throw std::runtime_error("测试目录冲突");
    }
    ~Scratch(){std::error_code error;fs::remove_all(directory,error);}
};
void check(bool value){
    if(!value)throw std::runtime_error("跨场景存档校验失败");
}
}

int main(int argc,char** argv){
    check(argc==2);
    const fs::path root=argv[1];
    const Scratch scratch;
    const auto file=scratch.directory/"world.sqlite3";
    const InstanceAddress a{1,11},b{1,12};
    uint64_t tool=0;
    EntityId avatar=0,drop=0;
    {
        GameHost host(root);
        check(host.enable_native_physics()==NAUTILUS_OK);
        host.start_host(root,nullptr,nullptr,2);
        check(host.create_universe(1,42));
        InstanceBinding traveler;
        for(auto id:{11u,12u}){
            check(host.create_planet({id,42,1}));
            check(host.place_planet(id,{1,int64_t(id)*1000,0,0}));
            check(host.define_scene({id+100})&&host.create_instance(id,id+100)&&host.mount_instance(id,{1,id}));
            check(host.create_player(id)&&host.create_character(id,nullptr,false)&&host.assign_character_owner(id,id));
            const auto binding=host.attach_player(id,id,{1,id});
            check(binding.has_value());
            if(id==11)traveler=*binding;
        }
        avatar=host.character_entity(11);
        drop=host.spawn_drop(a,{"nautilus_wood",1,SurfacePose{}});check(drop);
        lan::WorldStore store(file);
        store.checkpoint(host);
        store.wait();
        // 用第二个 SQLite 连接短暂挡住写入，验证无关实例仍可发布。
        sqlite3* blocker=nullptr;
        check(sqlite3_open(file.c_str(),&blocker)==SQLITE_OK);
        check(sqlite3_exec(blocker,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)==SQLITE_OK);
        store.checkpoint(host,{11});
        check(!store.ready(11)&&store.ready(12));
        check(sqlite3_exec(blocker,"ROLLBACK",nullptr,nullptr,nullptr)==SQLITE_OK);
        check(sqlite3_close(blocker)==SQLITE_OK);
        store.wait();
        check(store.ready(11)&&store.ready(12));
        tool=host.capture_character(11).stacks.front().item_id;
        // 两个独立物理世界同一步采集，增量提交必须保留两份角色与场景进度。
        for(auto id:{11u,12u}){
            auto& scene=host.surface_scene(id);
            check(host.select_local_view(id));
            check(scene.submit_player(scene.primary_session(),1,{},{},0,NAUTILUS_GATHER_WOOD)==NAUTILUS_OK);
        }
        check(host.schedule_host()==2);
        // 忙碌期间只能合并已有基线，完整保存不能读取工作线程中的半步数据。
        bool refused=false;
        try{host.save();}catch(const std::logic_error&){refused=true;}
        check(refused);
        store.checkpoint(host);
        auto previous=store.load(root);
        for(auto id:{11u,12u}){
            check(previous->character_location(id)->address.instance_id==id);
            check(!(previous->capture_character(id).collection_mask&NAUTILUS_FOUND_WOOD));
        }
        check(host.collect_host(true).size()==2&&host.has_simulation_assets());
        check(host.move_drop(drop,a,b,SurfacePose{}));
        store.commit_simulation_assets(host);
        auto loaded=store.load(root);
        check(loaded->drop(drop)&&loaded->entity(drop)->instance_id==12);
        for(auto id:{11u,12u})check(loaded->capture_character(id).collection_mask&NAUTILUS_FOUND_WOOD);
        const auto joined=host.move_player(traveler,b);check(joined.has_value());
        store.checkpoint(host);
        check(host.select_local_view(11));
        check(host.dispatch_input(*joined,1,input::RenameBag{0,"迁移后"})==NAUTILUS_OK);
        store.commit_simulation_assets(host);
        store.wait();
    }
    // 重开数据库，检查新地址、私人背包及休眠场景的恢复。
    lan::WorldStore reopened(file);
    auto host=reopened.load(root);
    check(host&&host->character_location(11).value().address==b);
    check(host->character_entity(11)==avatar&&host->drop(drop)&&host->entity(drop)->instance_id==12);
    check(host->capture_character(11).bag_names.front()=="迁移后");
    check(host->capture_character(12).bag_names.front()!="迁移后");
    check(host->enable_native_physics()==NAUTILUS_OK);
    const auto traveler=host->attach_player(11,11,b);
    check(traveler&&host->instance_view(12).cells().find(avatar));
    check(host->instance_view(12).cells().find(drop).value().layer==Layer::drop);
    const auto returned=host->move_player(*traveler,a);
    check(returned.has_value());
    check(host->instance_view(11).cells().find(avatar)&&!host->instance_view(11).cells().find(drop));
    check(host->capture_character(11).stacks.front().item_id==tool);
    // 只请求保存另一个实例，登船仍必须和旅行后的新地址一起建立基线。
    check(host->services().create_ship(7,a,2)&&host->services().board(*returned,7,0,0,1));
    const uint64_t selected[]={12};
    reopened.checkpoint_active(*host,selected);
    auto after=reopened.load(root);
    check(after->services().ship(7)->driver()==11&&after->character_location(11)->address==a);
    // 购星回执、产权与钱包必须在同一事务恢复。丢失回复后重试不再次收费。
    const auto buyer=after->attach_player(11,11,a);
    check(buyer.has_value());
    const auto gold=after->capture_character(11).gold;
    const auto quote=after->services().planet_quote(*buyer,12);
    check(quote&&after->services().buy_planet(*buyer,77,*quote));
    reopened.checkpoint_active(*after,selected);
    const auto paid=reopened.load(root);
    const auto retry=paid->attach_player(11,11,a);
    check(retry&&paid->services().buy_planet(*retry,77,*quote));
    check(paid->directory().owner(12)==11&&paid->capture_character(11).gold==gold-quote->amount);
}
