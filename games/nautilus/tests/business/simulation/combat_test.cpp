#include "nautilus/business/simulation/combat.hpp"
#include <cstdlib>
#include <iostream>

#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
using namespace nautilus::business::simulation::combat;

int main(int argc,char** argv){
    CHECK(argc==2);
    Service combat(42);
    combat.load_rules(argv[1]);
    ActorFacts actor{1,5,{AbilityKind::melee,AbilityPhase::active},true,true,true,.2,.5};
    HitFacts hit;
    hit.action_serial=actor.serial;
    hit.external_contact=true;
    hit.attack=3;
    TargetFacts target{2,true,0};
    Permission permission{1,2,false};
    auto resolve=[&]{return combat.resolve_action(actor,hit,target,permission);};
    CHECK(!resolve());
    permission.allowed=true;
    target.alive=false;
    CHECK(!resolve());
    target.alive=true;
    target.id=3;
    CHECK(!resolve());
    target.id=2;
    auto result=resolve();
    CHECK(result&&result->phase==AbilityPhase::active&&result->target==2&&result->attack.final_damage==3);
    CHECK(!resolve());
    target.id=permission.target=3;
    CHECK(resolve());
    hit.action_serial=4;
    CHECK(!resolve());
    hit.action_serial=5;
    CHECK(!resolve());

    // 只允许跨过有效段终点的最后一步结算。
    actor.serial=hit.action_serial=6;
    actor.execution.phase=AbilityPhase::recovery;
    actor.elapsed_s=.51;
    hit.blocked=hit.perfect=true;
    result=resolve();
    CHECK(result&&result->attack.blocked&&result->attack.final_damage==0);
    CHECK(!resolve());
    actor.elapsed_s=.53;
    target.id=permission.target=2;
    CHECK(!resolve());

    actor.serial=hit.action_serial=7;
    hit.blocked=hit.perfect=false;
    actor.execution.phase=AbilityPhase::active;
    actor.execution.kind=hit.kind=AbilityKind::contact_charge;
    actor.execution.target=2;
    target.id=permission.target=3;
    CHECK(!resolve());
    target.id=permission.target=2;
    CHECK(resolve());
    CHECK(!resolve());

    // 换动作后在途投射物仍归原发射者，命中、退场均令编号失效。
    actor.controlled=false;
    actor.execution={};
    hit.action_serial=0;
    hit.kind=AbilityKind::projectile;
    hit.projectile_id=8;
    CHECK(!resolve());
    CHECK(combat.launch(actor.id,8));
    CHECK(!combat.launch(actor.id,8));
    permission.allowed=false;
    CHECK(!resolve());
    permission.allowed=true;
    CHECK(resolve());
    target.id=permission.target=3;
    CHECK(!resolve());
    hit.projectile_id=9;
    CHECK(combat.launch(actor.id,9));
    combat.retire_projectile(9);
    CHECK(!resolve());
    hit.projectile_id=10;
    CHECK(combat.launch(actor.id,10));
    combat.retire_actor(actor.id);
    CHECK(!resolve());
}
