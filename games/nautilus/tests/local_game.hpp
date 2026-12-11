#pragma once
#include "nautilus/nautilus_game.hpp"
#include <stdexcept>
namespace nautilus {
// 仅诊断用组合快照，不进入生产领域模型。
struct PlayerData : CharacterData {
    uint64_t player_id=0,home_planet_id=0,current_planet_id=0;
    nautilus_vec3 p{0,1,0},f{0,0,-1};
    SavedPlayerMotion motion;
    PlayerData(uint64_t player=0,uint64_t home=0,uint64_t current=0,uint64_t balance=0,
               nautilus_vec3 position={0,1,0},nautilus_vec3 facing={0,0,-1},double health=30,uint32_t collected=0)
        :player_id(player),home_planet_id(home),current_planet_id(current),p(position),f(facing){gold=balance;hp=health;collection_mask=collected;}
};
// 仅测试装配预设：创建/销毁由独立角色域执行，Game 只处理驻留和控制。
// 正式宿主使用 GameHost，不向生产场景保留旧的玩家生命周期接口。
class LocalGame : public Game {
public:
    LocalGame(const std::filesystem::path& root,uint32_t seed,uint64_t player=1,uint64_t planet=1,
              uint32_t style=NAUTILUS_FOREST,const PlanetGeneration& generation={})
        :LocalGame(root,seed,player,planet,style,generation,std::make_shared<CharacterDomain>(root,generation.world)){}
    uint64_t create_test_player(uint64_t player){return add_player(player,nullptr,true);}
    uint64_t restore_test_player(const PlayerData& data){return add_player(data.player_id,&data,false);}
    bool remove_test_player(uint64_t session){
        if(!player_view(session,false))return false;
        const auto id=controlled_character(session);
        return release_control(session)&&unmount_character(id)&&domain_->destroy(id);
    }
    void grant_starter_items(){
        const auto* state=domain_->find(controlled_character(primary_session()));
        if(!state||!domain_->grant_starter_items(state->actor))throw std::runtime_error("starter grant");
    }
    bool equip_starter_main_hand(){
        const auto* state=domain_->find(controlled_character(primary_session()));
        return state&&domain_->equip_starter_main_hand(state->actor);
    }
    PlayerData capture_player()const{return capture_member(primary_session());}
    PlayerData capture_member(uint64_t session)const{
        const auto id=controlled_character(session);
        PlayerData data;static_cast<CharacterData&>(data)=domain_->capture(id);
        data.player_id=controlling_player(session);data.current_planet_id=planet_id();
        const auto p=character_pose(id);data.p=p.pose.p;data.f=p.pose.f;data.motion=p.motion;
        return data;
    }
    bool restore_player_and_planet(const PlayerData& player,const PlanetProgress& progress){
        if(tick()||player.current_planet_id!=planet_id()||!valid_pose({player.p,player.f}))return false;
        // 完整预检独立场景，错误存档不得改变当前诊断对象。
        Game candidate(root_,seed_,planet_id(),style_,generation_,std::make_shared<CharacterDomain>(root_,generation_.world));
        if(!candidate.restore_planet(progress))return false;
        const auto id=++next_id_;
        if(!domain_->create(id,&player,false))return false;
        const auto previous=primary_session();
        if(previous&&!remove_test_player(previous)){domain_->destroy(id);return false;}
        if(!restore_planet(progress)||!mount_character(id,ScenePose{{player.p,player.f},player.motion})){
            domain_->destroy(id);return false;
        }
        const auto session=take_control(id,player.player_id);
        if(!session){unmount_character(id);domain_->destroy(id);return false;}
        bind_local(session);return true;
    }
private:
    LocalGame(const std::filesystem::path& root,uint32_t seed,uint64_t player,uint64_t planet,
              uint32_t style,const PlanetGeneration& generation,std::shared_ptr<CharacterDomain> domain)
        :Game(root,seed,planet,style,generation,domain),domain_(std::move(domain)),root_(root),seed_(seed),style_(style),generation_(generation){
        const auto session=add_player(player,nullptr,false);
        if(!session)throw std::runtime_error("fixture player");
        bind_local(session);set_planet_owner(player);
    }
    uint64_t add_player(uint64_t player,const PlayerData* data,bool starter){
        if(!player)return 0;
        const auto id=++next_id_;
        if(!domain_->create(id,data,starter))return 0;
        std::optional<ScenePose> pose;
        if(data&&data->current_planet_id==planet_id())pose=ScenePose{{data->p,data->f},data->motion};
        if(!mount_character(id,pose)){domain_->destroy(id);return 0;}
        const auto session=take_control(id,player);
        if(!session){unmount_character(id);domain_->destroy(id);}
        return session;
    }
    std::shared_ptr<CharacterDomain> domain_;
    std::filesystem::path root_;
    uint32_t seed_,style_;
    PlanetGeneration generation_;
    uint64_t next_id_=0;
};
}
