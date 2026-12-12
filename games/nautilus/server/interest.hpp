#pragma once
#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/spatial/scene_grid.hpp"
#include "gamekit/interest/interest.hpp"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace nautilus::lan {
struct InterestRules {
    double near_m, mid_m, enter_m, leave_m;
    unsigned near_ticks, mid_ticks, far_ticks, combat_hold_ticks, snapshot_rows, motion_rows;
};
InterestRules load_interest_rules(const std::filesystem::path& file);

// 一颗活动星球共用一份空间索引与公共状态。分层和进出边界共用球面弧长。
struct InterestWorld {
    const InterestRules& rules;
    const SceneIndex& grid;
    std::vector<nautilus_actor> actors;
    std::vector<nautilus_motion_collider> colliders;
    std::unordered_map<uint64_t,size_t> indices,combat_indices;
    std::unordered_map<uint64_t,std::vector<uint64_t>> enemies;
    std::vector<nautilus_actor_combat_frame> combat;

    InterestWorld(const InterestRules& config,const SceneIndex& cells):rules(config),grid(cells){}
    void index_actors(){
        for(size_t i=0;i<actors.size();++i){
            indices.emplace(actors[i].id,i);
        }
    }
    InterestWorld(SurfaceScene& game,const InterestRules& config):InterestWorld(config,game.cells()){
        std::vector<std::pair<ActorId,ActorId>> targets;
        game.network_actors(actors,targets,&colliders);
        index_actors();
        for(auto [a,b]:targets){
            enemies[a].push_back(b);
            enemies[b].push_back(a);
        }
        combat.resize(game.combat_actor_count());
        game.read_combat_actors(combat);
        for(size_t i=0;i<combat.size();++i)combat_indices.emplace(combat[i].id,i);
    }
};

struct Interest {
    gamekit::interest::SubscriptionSet subscriptions;
    gamekit::interest::Delta delta;
    std::unordered_set<uint64_t> cartesian_members;
    std::unordered_map<uint64_t,uint64_t> fighting_until,motion_sent;
    std::vector<uint64_t> players;

    void select(const InterestWorld& world,uint64_t self,uint64_t tick,const std::unordered_set<uint64_t>& online){
        const auto& rules=world.rules;
        const auto p=world.actors.at(world.indices.at(self)).p;
        std::vector<gamekit::interest::Candidate> candidates;
        const auto add=[&](uint64_t id,bool priority){
            if(auto it=world.indices.find(id);it!=world.indices.end()){
                candidates.push_back({id,world.grid.distance(p,world.actors[it->second].p),priority});
            }
        };
        for(const auto& hit:world.grid.range_candidates(p,rules.leave_m,layer(Layer::actor)))add(hit.id,false);
        // 距离外的交战与近期命中对象也要提交，模块按编号合并重叠候选。
        if(auto it=world.enemies.find(self);it!=world.enemies.end())
            for(auto id:it->second)add(id,true);
        std::erase_if(fighting_until,[&](const auto& entry){return entry.second<tick;});
        for(const auto& [id,until]:fighting_until)add(id,true);

        delta=subscriptions.select({rules.near_m,rules.mid_m,rules.enter_m,rules.leave_m,
            rules.near_ticks,rules.mid_ticks,rules.far_ticks,rules.snapshot_rows},self,tick,candidates);
        for(auto id:delta.left)motion_sent.erase(id);
        players.clear();
        for(auto id:online)if(subscriptions.members().contains(id))players.push_back(id);
        std::sort(players.begin(),players.end());
    }

    // 位置通道只选择在线远端玩家，实际发送刻度独立于可靠帧的周期起点。
    std::vector<gamekit::interest::DueUpdate> motion_updates(uint64_t self,uint64_t tick,const InterestRules& rules) const{
        std::vector<gamekit::interest::DueUpdate> due;
        for(auto id:players){
            if(id==self)continue;
            const auto& sub=subscriptions.members().at(id);
            const auto it=motion_sent.find(id);
            const uint64_t sent=it==motion_sent.end()?0:it->second;
            if(tick>=sent&&tick-sent>=sub.period)due.push_back({id,sent+sub.period,sub.period,sub.priority});
        }
        gamekit::interest::select_updates(due,rules.motion_rows,rules.far_ticks);
        return due;
    }
};
}
