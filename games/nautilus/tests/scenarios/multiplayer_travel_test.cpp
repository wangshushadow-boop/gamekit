#include "scenario.hpp"
#include "../building_ids.hpp"
#include <algorithm>
#include <array>

using namespace nautilus;
using test::step;

namespace {
constexpr InstanceAddress ground{1,101},space{1,200};
const std::string leader_key(64,'a'),peer_key(64,'b');

void tick(GameHost& host){
    const auto count=host.schedule_host();
    CHECK(count&&host.collect_host(true).size()==count);
}

void encounter(GameHost& host){
    step("两人从掠夺者两侧登录同一地表，确认初始装备并组队");
    // 先让太空实例持有写权限，直至明确收取结果，避免依赖线程速度。
    CHECK(host.activate_instance(space)&&host.schedule_host()==1);
    CHECK(host.activate_instance(ground));
    auto& scene=host.surface_scene(ground.instance_id);
    const auto spawns=scene.capture_planet(0).spawns;
    const auto raider=std::ranges::find(spawns,"nautilus_raider",&SpawnIdentity::definition_id);
    CHECK(raider!=spawns.end());
    for(auto player:{11u,12u}){
        const auto character=player+80;
        CHECK(host.create_player(player,player==11?leader_key:peer_key));
        CHECK(host.create_character(character)&&host.assign_character_owner(player,character));
        Pose start{raider->pose.p,toward(raider->pose.p,Pose{}.p)};
        turn(start,player==11?-.6:.6);
        advance(start,1.2/scene.radius());
        start.f=toward(start.p,raider->pose.p);
        CHECK(host.place_character(character,ground,SurfacePose{start,{}}));
        const auto data=host.capture_character(character);
        CHECK(std::ranges::any_of(data.equipped,[](const auto& item){
            return item.slot==NAUTILUS_SLOT_MAIN_HAND&&item.definition_id=="nautilus_sword";
        }));
    }
    const auto a=host.connect_player(leader_key),b=host.connect_player(peer_key);
    CHECK(a&&b&&a->address==ground&&b->address==ground);
    auto& services=host.services();
    CHECK(services.create_party(*a)&&services.invite_member(*a,12)&&services.join_party(*b,11));
    const auto revision=services.membership(11)->revision;
    step("太空繁忙时拒绝全队旅行，原地走位后同时攻击，核对命中和生命值");
    CHECK(host.destination(1,0,space.instance_id,11)==space&&host.instance_busy(space.instance_id));
    CHECK(!services.travel_party(*a,revision,space));
    const auto start=std::get<SurfacePose>(host.character_location(91)->placement).pose;
    CHECK(host.post_motion(*a,1,input::Move{start.f,{},0,0,0,1,true}));
    CHECK(host.collect_host(true)==std::vector<uint64_t>{space.instance_id});
    tick(host);
    CHECK(scene.movement_ack(a->session)==1);
    CHECK(angular(start.p,spatial_position(host.character_location(91)->placement))>0);
    const input::Move strike{{},{},0,NAUTILUS_PRIMARY_ACTION,raider->id,2,true};
    CHECK(host.dispatch_input(*a,2,strike)==NAUTILUS_OK&&host.dispatch_input(*b,2,strike)==NAUTILUS_OK);
    std::set<EntityId> attackers;
    double damage=0;
    for(int i=0;i<50&&attackers.size()<2;++i){
        tick(host);
        std::array<nautilus_impact,64> impacts{};
        for(uint32_t j=0,n=scene.read_impacts(impacts);j<n;++j){
            const auto& hit=impacts[j];
            if(hit.target_id!=raider->id)continue;
            CHECK(hit.damage>0&&attackers.insert(hit.attacker_id).second);
            damage+=hit.damage;
        }
    }
    CHECK(attackers.contains(host.character_entity(91))&&attackers.contains(host.character_entity(92)));
    const auto after=scene.capture_planet(scene.tick()).spawns;
    const auto target=std::ranges::find(after,raider->id,&SpawnIdentity::id);
    CHECK(target!=after.end()&&target->hp==std::max(0.,raider->hp-damage));
    step("整队重试抵达太空，旧地表输入失效，两人通过星图分别返回同一分线");
    const auto moved=services.travel_party(*a,revision,space);
    CHECK(moved&&moved->size()==2&&host.dispatch_input(*a,3,strike)==NAUTILUS_DENIED);
    for(const auto& member:*moved){
        CHECK(member.address==space&&host.destination(1,0,ground.instance_id,member.player_id)==ground);
        CHECK(host.move_player(member,ground));
    }
}

uint64_t berries(const CharacterData& player){
    const auto item=std::ranges::find(player.stacks,"nautilus_berry",&SavedStack::definition_id);
    CHECK(item!=player.stacks.end());
    return item->quantity;
}

uint64_t check_store(const GameHost& host,const InstanceBinding& owner,uint64_t building){
    const auto& scene=host.surface_scene(ground.instance_id);
    std::vector<nautilus_player_item> rows;
    CHECK(scene.player_warehouse_items(owner.session,building,rows)==NAUTILUS_OK&&rows.size()==1);
    CHECK(std::string_view(rows.front().definition_id)=="nautilus_berry"&&rows.front().quantity==3);
    return rows.front().id;
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    auto host=std::make_unique<GameHost>(argv[1]);
    CHECK(host->create_universe(1,42)&&host->create_planet({7,42,1,true})&&host->place_planet(7,{1}));
    CHECK(host->define_scene({10,SceneKind::surface,true})&&host->define_scene({20,SceneKind::space}));
    CHECK(host->create_instance(101,10)&&host->mount_instance(101,{1,7})&&host->set_spawn(1,101));
    CHECK(host->create_instance(200,20)&&host->mount_instance(200,{1}));
    host->start_host(argv[1],nullptr,nullptr,2);
    encounter(*host);
    step("队长制作并放置私人仓库，存入三颗浆果，队友无权取出");
    const auto owner=host->online_players().at(11),peer=host->online_players().at(12);
    const auto initial=host->capture_character(91);
    const auto item=std::ranges::find(initial.stacks,"nautilus_berry",&SavedStack::definition_id);
    CHECK(item!=initial.stacks.end());
    bool committed=false;
    CHECK(host->transact_asset(owner,1,1,"craft",asset::Command{asset::Craft{test_buildings::warehouse}},committed)==NAUTILUS_CRAFTED&&committed);
    const asset::Command build=asset::Build{test_buildings::warehouse,NAUTILUS_ASSET_PRIVATE};
    CHECK(host->transact_asset(owner,2,2,"build",build,committed)==NAUTILUS_PLACED&&committed);
    const auto buildings=host->surface_scene(101).buildings();
    CHECK(buildings.size()==1);
    const auto warehouse=buildings.front().id;
    const asset::Command deposit=asset::Facility{warehouse,NAUTILUS_DEPOSIT,item->item_id,3};
    const auto request="deposit "+std::to_string(warehouse)+" "+std::to_string(item->item_id)+" 3";
    CHECK(host->transact_asset(owner,3,3,request,deposit,committed)==NAUTILUS_OK&&committed);
    const auto stored=check_store(*host,owner,warehouse);
    const asset::Command withdraw=asset::Facility{warehouse,NAUTILUS_WITHDRAW,stored,1};
    CHECK(host->transact_asset(peer,1,1,"withdraw",withdraw,committed)==NAUTILUS_DENIED&&committed);
    const auto leader_data=host->capture_character(91),peer_data=host->capture_character(92);
    CHECK(berries(leader_data)+3==item->quantity);
    auto verify=[&](const InstanceBinding& leader,const InstanceBinding& other){
        CHECK(host->online_players().size()==2&&leader.address==space&&other.address==ground);
        for(const auto& binding:{leader,other}){
            const auto character=binding.character_id;
            const auto entity=host->character_entity(character);
            CHECK(host->character_location(character)->address==binding.address);
            CHECK(host->entity(entity)->instance_id==binding.address.instance_id);
            CHECK(host->services().membership(binding.player_id)->party==11);
            for(auto address:{ground,space})
                CHECK(bool(host->instance_view(address.instance_id).cells().find(entity))==(address==binding.address));
        }
        test::same_assets(leader_data,host->capture_character(91));
        test::same_assets(peer_data,host->capture_character(92));
        const auto first=test::instances(leader_data),second=test::instances(peer_data);
        CHECK(stored&&!first.contains(stored)&&!second.contains(stored));
        for(auto id:first)CHECK(!second.contains(id));
        CHECK(host->entity(warehouse)->instance_id==101&&!host->instance_view(200).cells().find(warehouse));
        CHECK(host->replay_asset(leader,3,ground,request)==NAUTILUS_OK);
    };
    step("队长独自进入太空，队友留在地表，旧绑定不能再移动、取货或断开新会话");
    const auto away=host->move_player(owner,space);
    CHECK(away&&!host->disconnect_player(owner));
    const input::Move fly{{1,0,0},{},0,0,0,1,true};
    CHECK(!host->post_motion(owner,4,fly));
    CHECK(host->transact_asset(owner,5,4,"withdraw",withdraw,committed)==NAUTILUS_DENIED&&!committed);
    verify(*away,peer);
    step("双方断线并重新登录，核对唯一驻留、随身物品实例和队伍身份");
    CHECK(host->disconnect_player(*away)&&host->disconnect_player(peer));
    const auto again=host->connect_player(leader_key),guest=host->connect_player(peer_key);
    CHECK(again&&guest&&!host->connect_player(leader_key)&&!host->connect_player(peer_key));
    CHECK(!host->post_motion(*away,1,fly)&&!host->disconnect_player(peer));
    verify(*again,*guest);
    step("保存后销毁宿主，重新加载并返航，核对原仓库物品编号和重复存入回执");
    const auto saved=host->save();
    host.reset();
    host=GameHost::restore(argv[1],saved,false);
    CHECK(host);
    host->start_host(argv[1],nullptr,nullptr,2);
    const auto restored=host->connect_player(leader_key),other=host->connect_player(peer_key);
    CHECK(restored&&other&&!host->post_motion(*again,1,fly)&&!host->disconnect_player(*guest));
    verify(*restored,*other);
    const auto back=host->move_player(*restored,ground);
    CHECK(back&&back->address==other->address);
    CHECK(host->transact_asset(*back,1,3,request,deposit,committed)==NAUTILUS_OK&&!committed);
    CHECK(check_store(*host,*back,warehouse)==stored);
    test::same_assets(leader_data,host->capture_character(91));
    test::same_assets(peer_data,host->capture_character(92));
}
