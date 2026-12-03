#include "nautilus/nautilus_game.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

// 隔离战斗时序与障碍物分布：本测试让几何查询全部通行；碰撞由原有独立测试覆盖。
static int32_t clear_query(void*,const double*,const double*,uint32_t,double,double,int32_t){return 0;}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_config(root/"world.yaml");
    Game game(root,42);
    const auto target=game.snapshot().actors[2];
    const auto spawn=game.capture_player();
    auto player=spawn;
    Pose start{target.p,toward(target.p,spawn.p)};
    advance(start,1./config.radius);
    player.p=start.p;player.f=toward(start.p,target.p);
    CHECK(game.restore_split(player,game.capture_planet(0)));
    game.set_spatial_query({clear_query,nullptr});
    const auto source=game.snapshot().actors[0].id;
    CHECK(game.submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,target.id)==NAUTILUS_OK);
    game.update(20);
    CHECK(game.attack_state().stage==NAUTILUS_ATTACK_WINDUP);
    std::array<nautilus_impact,256> events{};
    CHECK(game.read_impacts(events)==0&&game.snapshot().actors[2].hp==target.hp);
    // 每次最多补算十步；逐步推进直至第一次实际命中。
    uint32_t count=0;nautilus_impact first{};
    for(int i=0;i<50&&!count;++i){
        game.update(20);
        for(uint32_t j=0,n=game.read_impacts(events);j<n;++j)
            if(events[j].attacker_id==source){first=events[j];++count;}
    }
    CHECK(count==1&&first.target_id==target.id&&first.damage==5);
    CHECK((first.flags&NAUTILUS_IMPACT_STAGGER)&&valid_unit(first.p)&&valid_unit(first.direction));
    CHECK(game.attack_state().stage==NAUTILUS_ATTACK_ACTIVE);
    CHECK(game.snapshot().actors[2].hp==target.hp-first.damage);
    // 击退受碰撞接口控制，位移不超过配置；硬直期间不会推进 AI 反击计时。
    for(int i=0;i<10;++i)game.update(20);
    auto after=game.snapshot().actors[2];
    CHECK(angular(first.p,after.p)*config.radius>0.01);
    CHECK(angular(first.p,after.p)*config.radius<=config.knockback_m+.01);
    CHECK(after.mode==NAUTILUS_WINDUP);
    for(uint32_t i=0,n=game.read_impacts(events);i<n;++i)CHECK(events[i].attacker_id!=source);
    CHECK(game.read_impacts(events)==0);
    // 重新发起攻击，逐步推进，最终击杀事件保留真实死亡地点；不要求目标回到巢穴。
    bool killed=false;
    for(int attack=0;attack<8&&!killed;++attack){
        for(int i=0;i<100&&game.attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)game.update(20);
        CHECK(game.submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,target.id)==NAUTILUS_OK);
        for(int i=0;i<100&&!killed;++i){
            game.update(20);
            for(uint32_t j=0,n=game.read_impacts(events);j<n;++j){
                const auto& e=events[j];
                if(e.target_id==target.id&&(e.flags&NAUTILUS_IMPACT_KILLED)){
                    const auto dead=game.snapshot().actors[2];
                    CHECK(dead.mode==NAUTILUS_REST&&dead.hp==0&&dead.id==target.id);
                    CHECK(angular(dead.p,e.p)*config.radius<.001);
                    killed=true;
                }
            }
            if(game.attack_state().stage==NAUTILUS_ATTACK_IDLE)break;
        }
    }
    CHECK(killed);
    return 0;
}
