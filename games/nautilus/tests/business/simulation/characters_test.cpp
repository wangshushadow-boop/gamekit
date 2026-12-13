#include "nautilus/business/simulation/characters.hpp"
#include "nautilus/game_host.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace nautilus;
namespace chars=business::simulation::characters;
namespace prof=gamekit::profession;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

static void check_life(GameHost& host){
    const auto& directory=host.directory();
    const auto data=host.capture_character(11);
    const auto view=chars::control_view(directory,ControlAccess::owned,11,11,data,0);
    CHECK(view&&view->owner_id==11&&view->eligible&&view->life_state==chars::LifeState::alive);
    CHECK(view->hp==data.hp&&view->stamina==data.stamina);
    CHECK(!chars::control_view(directory,ControlAccess::owned,11,12,data,0));
    CHECK(!chars::control_view(directory,ControlAccess::owned,12,11,data,0)->eligible);
    CHECK(chars::control_view(directory,ControlAccess::any,12,11,data,0)->eligible);
    CHECK(!chars::control_view(directory,ControlAccess::any,99,11,data,0)->eligible);
    CHECK(chars::choose_character(directory,11)==11&&chars::choose_character(directory,99)==0);

    // 只在受控快照中模拟命中。临界点过后只允许按重生时钟复活。
    auto target=host.capture_character(12);
    target.hp=0;
    const auto down=chars::control_view(directory,ControlAccess::owned,12,12,target,0.5);
    CHECK(down&&!down->eligible&&down->life_state==chars::LifeState::downed);
    CHECK(chars::can_rescue(*view,*down)&&!chars::can_rescue(*down,*down));
    CHECK(!chars::can_respawn(down->life_state,0));
    const auto dead=chars::control_view(directory,ControlAccess::owned,12,12,target,0);
    CHECK(dead&&!dead->eligible&&!chars::can_rescue(*view,*dead));
    CHECK(!chars::can_respawn(dead->life_state,1)&&chars::can_respawn(dead->life_state,0));
    CHECK(!chars::life_state(-1,0)&&!chars::life_state(0,-1));
    CHECK(!chars::life_state(std::numeric_limits<double>::quiet_NaN(),0));
    CHECK(host.capture_character(12).hp>0);
}

static void check_restore(const WorldDirectory& directory){
    chars::Service service;
    CHECK(!service.practice(directory,999,{1,{3}},2,1));
    CHECK(!service.practice(directory,11,{1,{3,3}},2,1));
    CHECK(service.practice(directory,11,{1,{3}},2,1));
    CHECK(service.practice(directory,12,{1,{3}},1,1));
    const auto saved=service.save();
    auto corrupt=YAML::Clone(saved);
    corrupt[1]["proficiency"]=4;
    CHECK(!service.restore(corrupt)&&service.progress(12,1)->proficiency==1);
    corrupt=YAML::Clone(saved);
    corrupt.push_back(saved[0]);
    CHECK(!service.restore(corrupt)&&service.valid_for(directory));
    CHECK(service.restore(saved)&&!service.valid_for(WorldDirectory{}));
    service.erase(11);
    CHECK(!service.progress(11,1)&&service.progress(12,1));
}

int main(int argc,char** argv){
    CHECK(argc==2);
    auto host=GameHost::create_local(argv[1],42,11,22,1);
    const auto binding=host->online_players().at(11);
    CHECK(host->create_player(12)&&host->create_character(12)&&host->assign_character_owner(12,12));
    CHECK(!host->attach_player(12,11,binding.address)&&!host->attach_player(11,11,binding.address));
    CHECK(host->online_players().size()==1&&host->online_players().at(11)==binding);
    check_life(*host);
    check_restore(host->directory());

    const prof::Definition craft{1,{5,12}};
    CHECK(host->practice_profession(binding,craft,6,1)&&host->practice_profession(binding,craft,6,1));
    CHECK(!host->practice_profession(binding,craft,4,1)&&!host->practice_profession(binding,{1,{2}},1,2));
    CHECK(host->profession_progress(11,1)==(prof::Progress{6,1}));
    CHECK(!host->profession_progress(12,1)&&host->practice_profession(binding,{2,{8}},3,1));
    const auto entity=host->character_entity(11);
    host=GameHost::restore(argv[1],host->save(),false);
    CHECK(!host->practice_profession(binding,craft,3,2));
    const auto rejoined=host->attach_player(11,11,binding.address);
    CHECK(rejoined&&rejoined->generation>binding.generation&&host->character_entity(11)==entity);
    CHECK(host->practice_profession(*rejoined,craft,6,1)&&host->profession_progress(11,1)->proficiency==6);
    CHECK(host->practice_profession(*rejoined,craft,100,2)&&host->profession_progress(11,1)==(prof::Progress{12,2}));
    CHECK(!host->practice_profession(*rejoined,craft,6,1)&&!host->practice_profession(*rejoined,craft,1,3));
    CHECK(host->profession_progress(11,2)==(prof::Progress{3,0}));
}
