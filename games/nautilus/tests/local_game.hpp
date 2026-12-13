#pragma once
#include "nautilus/game_host.hpp"
#include <stdexcept>
#include <algorithm>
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

// 测试预设也只通过正式宿主创建、驻留、控制和恢复，不再继承场景或绕过私有关系协议。
class LocalGame {
public:
    LocalGame(const std::filesystem::path& root,uint32_t seed,uint64_t player=1,uint64_t planet=1,
              uint32_t planet_type_id=1,const PlanetGeneration& generation={})
        :root_(root),seed_(seed),planet_(planet),planet_type_id_(planet_type_id),generation_(generation),host_(make_world({})){
        if(!add_player(*host_,++next_id_,player,nullptr,false)||!host_->claim_planet(player,planet_)||!host_->select_local_view(player))
            throw std::runtime_error("fixture player");
    }
    SurfaceScene* operator->(){return &host_->surface_scene(instance_id_);}
    const SurfaceScene* operator->()const{return &host_->surface_scene(instance_id_);}
    uint32_t update(double elapsed_ms){return host_->update(elapsed_ms);}
    void pause(){host_->pause_local();}
    void set_time(uint64_t tick){environment_tick_=tick;operator->()->set_time(tick);}
    void set_spatial_query(gamekit::spatial::SpatialQuery query){spatial_=query;operator->()->set_spatial_query(query);}
    void set_pose_sampler(nautilus_pose_sampler sampler,void* user){sampler_=sampler;sampler_user_=user;operator->()->set_pose_sampler(sampler,user);}
    void apply_section(const std::string& domain,const char* yaml,bool validate_only){
        host_->apply_section(domain,yaml,validate_only);
        if(!validate_only)tuning_.insert_or_assign(domain,yaml);
    }
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
        host_->apply_rules(root,path,validate_only);if(!validate_only)root_=root;
    }
    void enable_planet_physics(){
        if(host_->enable_native_physics()!=NAUTILUS_OK)throw std::runtime_error("fixture native physics");
        native_=true;
    }
    uint64_t create_test_player(uint64_t player){return add_player(*host_,++next_id_,player,nullptr,true);}
    uint64_t reconnect_test_player(uint64_t player){
        for(const auto& [id,owner]:host_->directory().character_owners())if(owner==player){
            const auto binding=host_->attach_player(player,id,{host_->universe_id(),instance_id_});
            return binding?binding->session:0;
        }
        return 0;
    }
    bool remove_test_player(uint64_t session){
        auto& scene=*operator->();if(!scene.player_view(session,false))return false;
        const auto id=scene.controlled_character(session),player=scene.controlling_player(session);
        return host_->release_player_control(player)&&host_->remove_character_from_scene(id);
    }
    void grant_starter_items(){
        const auto id=operator->()->controlled_character(operator->()->primary_session());
        if(!host_->grant_starter_items(id))throw std::runtime_error("starter grant");
    }
    PlayerData capture_player()const{return capture_member(operator->()->primary_session());}
    PlayerData capture_member(uint64_t session)const{
        const auto& scene=*operator->();const auto id=scene.controlled_character(session);
        PlayerData data;static_cast<CharacterData&>(data)=host_->capture_character(id);
        data.player_id=scene.controlling_player(session);data.current_planet_id=planet_;
        data.home_planet_id=host_->directory().home(data.player_id);
        const auto location=host_->character_location(id);
        const auto& pose=std::get<SurfacePose>(location.value().placement);
        data.p=pose.pose.p;data.f=pose.pose.f;data.motion=pose.motion;
        return data;
    }
    bool restore_player_and_planet(const PlayerData& player,const PlanetProgress& progress){
        if(operator->()->tick()||player.current_planet_id!=planet_||!valid_surface_placement({{player.p,player.f},player.motion}))return false;
        try{
            auto state=progress;state.saved_tick=0;
            // 诊断快照没有完整世界头，先恢复所有持久实例的水位，再让商人和 NPC 发号。
            uint64_t next_item=1;
            for(const auto& row:player.stacks)next_item=std::max(next_item,row.item_id+1);
            for(const auto& row:player.equipped)next_item=std::max(next_item,row.item_id+1);
            for(const auto& facility:state.facilities)for(const auto& row:facility.items)
                next_item=std::max(next_item,row.item_id+1);
            auto next=make_world(state,next_item);
            const auto id=next_id_+1;
            if(!add_player(*next,id,player.player_id,&player,false)||!next->claim_planet(player.player_id,planet_)||
                !next->select_local_view(player.player_id))return false;
            auto& scene=next->local_surface();
            for(const auto& [domain,yaml]:tuning_)next->apply_section(domain,yaml.c_str(),false);
            scene.set_spatial_query(spatial_);scene.set_pose_sampler(sampler_,sampler_user_);scene.set_time(environment_tick_);
            if(native_&&next->enable_native_physics()!=NAUTILUS_OK)return false;
            host_.swap(next);next_id_=id;return true;
        }catch(const std::exception&){return false;}
    }
private:
    std::unique_ptr<GameHost> make_world(const std::optional<PlanetProgress>& progress,uint64_t next_item=1)const{
        EntityId next=1;
        if(progress){
            for(auto row:progress->spawns)next=std::max(next,row.id+1);
            for(auto row:progress->bushes)next=std::max(next,row.id+1);
            for(auto row:progress->buildings)next=std::max(next,row.id+1);
            for(auto id:progress->resource_ids)next=std::max(next,id+1);
        }
        auto host=std::make_unique<GameHost>(root_,next_item,next);const auto universe=host->universe_id();
        if(!host->define_scene({1}))throw std::runtime_error("fixture definition");
        if(!host->create_universe(universe,seed_)||!host->create_planet({planet_,seed_,planet_type_id_})||
            !host->place_planet(planet_,{universe,0,0,0})||!host->create_instance(instance_id_,1,SurfaceInstanceData{generation_,progress})||
            !host->mount_instance(instance_id_,{universe,planet_})||!host->set_instance_activity(instance_id_,InstanceActivity::always))
            throw std::runtime_error("fixture surface");
        return host;
    }
    static uint64_t add_player(GameHost& host,uint64_t id,uint64_t player,const PlayerData* data,bool starter){
        if(!player)return 0;
        for(const auto& [character,owner]:host.directory().character_owners())if(owner==player)return 0;
        if(!host.directory().players().contains(player)&&!host.create_player(player))return 0;
        if(!host.create_character(id,data,starter))return 0;
        if(!host.assign_character_owner(player,id)){host.destroy_character(id);return 0;}
        auto rollback=[&]{host.unassign_character_owner(id);host.destroy_character(id);};
        const InstanceAddress address{host.universe_id(),instance_id_};
        std::optional<ScenePlacement> pose;
        if(data)pose=SurfacePose{{data->p,data->f},data->motion};
        if(!host.place_character(id,address,pose)){rollback();return 0;}
        const auto binding=host.control_character(player,id);
        if(!binding){host.remove_character_from_scene(id);rollback();return 0;}
        return binding->session;
    }
    static constexpr uint64_t instance_id_=1;
    std::filesystem::path root_;
    uint32_t seed_;
    uint64_t planet_;
    uint32_t planet_type_id_;
    PlanetGeneration generation_;
    std::unique_ptr<GameHost> host_;
    uint64_t next_id_=0,environment_tick_=0;
    bool native_=false;
    std::map<std::string,std::string> tuning_;
    gamekit::spatial::SpatialQuery spatial_{};
    nautilus_pose_sampler sampler_=nullptr;
    void* sampler_user_=nullptr;
};
}
