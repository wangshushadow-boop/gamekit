#include "nautilus/nautilus_game.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const auto root=std::filesystem::path(argv[1]);
    Game game(root,42);
    auto initial=game.snapshot();
    CHECK(initial.actors[0].hp==30&&initial.actors[0].attack==5&&initial.berries==0&&initial.bush_count==1);
    CHECK(initial.actors[1].hp==12&&initial.actors[2].attack==8);
    CHECK(game.submit_input(2,0,0,0)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(game.update(10)==0&&game.update(100)==5&&game.update(90)==5);
    CHECK(game.snapshot().tick==10);
    CHECK(game.update(1000)==10&&game.snapshot().tick==20);
    game.pause();CHECK(game.update(10)==0);
    CHECK(game.submit_input(0,0,0,NAUTILUS_INTERACT)==0);
    CHECK(game.update(10)==1&&game.snapshot().berries==1);
    CHECK(game.submit_input(0,0,0,NAUTILUS_PLANT)==0);
    CHECK(game.update(20)==1&&game.snapshot().berries==0&&game.snapshot().bush_count==2);
    auto saved=game.save();auto bushes=game.bushes();
    Game restored(root,42);CHECK(restored.restore_initial(saved,bushes));
    CHECK(restored.snapshot().bush_count==2&&restored.snapshot().actors[0].hp==30);
    auto bad=saved;bad.hp=0;
    Game rejected(root,42);CHECK(!rejected.restore_initial(bad,bushes));
    CHECK(rejected.snapshot().bush_count==1&&rejected.snapshot().berries==0);
    auto traveler=Pose{};
    for(int i=0;i<1000;++i)advance(traveler,2*std::numbers::pi/1000);
    CHECK(traveler.p.y>.999999&&valid_pose(traveler));
    Game moving(root,42);
    CHECK(moving.submit_input(1,0,0,0)==0);
    for(int i=0;i<5;++i)moving.update(200);
    CHECK(moving.snapshot().actors[0].p.z<-.05);
    CHECK(moving.submit_input(0,0,0,NAUTILUS_JUMP)==0);
    moving.update(20);CHECK(moving.snapshot().height>0);
    // 兔子经通用 AI 选择最近成熟果丛，向其移动；不要求平面坐标。
    Game foraging(root,42);auto berry=foraging.bushes()[0].p;
    const auto start_distance=angular(foraging.snapshot().actors[1].p,berry);
    for(int i=0;i<5;++i)foraging.update(200);
    CHECK(angular(foraging.snapshot().actors[1].p,berry)<start_distance);
    // 从真实存档恢复到兔子旁，检查喂食使用 Inventory。
    Game feeding(root,42);auto food=feeding.save();food.berries=1;
    auto rabbit=feeding.snapshot().actors[1];food.p=rabbit.p;food.f=rabbit.f;
    CHECK(feeding.restore_initial(food,feeding.bushes()));
    CHECK(feeding.submit_input(0,0,0,NAUTILUS_INTERACT)==0);feeding.update(20);
    CHECK(feeding.snapshot().berries==0&&feeding.snapshot().friendship==1);
    // 固定站位触发真实 Combat、Character 与 Equipment 联动。
    Game fighting(root,42);auto combat_save=fighting.save();
    const auto pose=place(4,-5,30);
    const auto beast=fighting.snapshot().actors[2];
    combat_save.p=pose.p;combat_save.f=toward(pose.p,beast.p);
    CHECK(fighting.restore_initial(combat_save,fighting.bushes()));
    CHECK(fighting.submit_input(0,0,0,NAUTILUS_ATTACK)==0);fighting.update(200);
    CHECK(fighting.snapshot().actors[2].hp==7&&fighting.snapshot().actors[2].mode==NAUTILUS_WINDUP);
    for(int i=0;i<8;++i)fighting.update(200);
    CHECK(fighting.snapshot().actors[0].hp<30);
    Game dying(root,42);combat_save.hp=1;CHECK(dying.restore_initial(combat_save,dying.bushes()));
    auto old=dying.snapshot().actors[0].id;
    CHECK(dying.submit_input(0,0,0,NAUTILUS_ATTACK)==0);
    for(int i=0;i<10;++i)dying.update(200);
    auto player=dying.snapshot().actors[0];
    CHECK(player.id!=old&&player.hp==30&&player.attack==5);
    Game trading(root,42);
    const auto trade_action=[&](uint32_t a){CHECK(trading.submit_input(0,0,0,a)==0);trading.update(20);};
    CHECK(trading.shop().gold==20&&trading.shop().merchant_gold==1000);
    trade_action(NAUTILUS_INTERACT);trade_action(NAUTILUS_SELL_BERRY);
    CHECK(trading.shop().gold==23&&trading.snapshot().berries==0&&trading.shop().merchant_berries==21);
    trade_action(NAUTILUS_BUY_SEED);CHECK(trading.shop().gold==21&&trading.shop().seeds==1);
    trade_action(NAUTILUS_PLANT);CHECK(trading.shop().seeds==0&&trading.snapshot().bush_count==2);
    trade_action(NAUTILUS_BUY_TOOL);CHECK(trading.shop().gold==6&&trading.shop().tool_owned==1&&trading.snapshot().actors[0].attack==5);
    trade_action(NAUTILUS_EQUIP_TOOL);CHECK(trading.shop().tool_equipped==1&&trading.snapshot().actors[0].attack==9);
    trade_action(NAUTILUS_BUY_TOOL);CHECK(trading.shop().gold==6&&trading.shop().merchant_tool_stock==0);
    auto full=trading.save_v2();auto legacy=full.base;legacy.version=1;
    Game economy_restored(root,42);CHECK(economy_restored.restore_initial(legacy,trading.bushes())&&economy_restored.restore_shop(full));
    CHECK(economy_restored.shop().gold==6&&economy_restored.snapshot().actors[0].attack==9&&economy_restored.shop().merchant_berries==21);
    std::array<nautilus_event,128> events{};CHECK(game.read_events(events)>=2);
    std::cout<<"Nautilus native gameplay passed\n";
}
