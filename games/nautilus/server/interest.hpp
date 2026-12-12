#pragma once
#include "nautilus/surface_scene.hpp"
#include "nautilus/spatial/spatial_hash.hpp"
#include <numbers>
#include <tuple>
#include <unordered_set>

namespace nautilus::lan {
struct InterestRules {
    double near_m, mid_m, enter_m, leave_m;
    unsigned near_ticks, mid_ticks, far_ticks, combat_hold_ticks, snapshot_rows, motion_rows;
};
InterestRules load_interest_rules(const std::filesystem::path& file);

// 一颗活动星球共用一份空间索引与公共状态。用弦长平方比较等价的地表弧长。
struct InterestWorld {
    const InterestRules& rules;
    double radius,near2,mid2,enter2,leave2;
    const CellGrid& grid;
    std::vector<nautilus_actor> actors;
    std::vector<nautilus_motion_collider> colliders;
    std::unordered_map<uint64_t,size_t> indices,combat_indices;
    std::unordered_map<uint64_t,std::vector<uint64_t>> enemies;
    std::vector<nautilus_actor_combat_frame> combat;

    InterestWorld(const InterestRules& config,const CellGrid& cells):rules(config),radius(cells.radius()),grid(cells){
        auto chord2=[&](double meters){
            const double chord=2*std::sin(std::min(std::numbers::pi,meters/radius)*.5);
            return chord*chord+1e-12;
        };
        near2=chord2(rules.near_m);
        mid2=chord2(rules.mid_m);
        enter2=chord2(rules.enter_m);
        leave2=chord2(rules.leave_m);
    }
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

struct Subscription {
    unsigned period=0;
    uint64_t sent=0,motion_sent=0;
    bool fighting=false;
};

struct Interest {
    std::unordered_map<uint64_t,Subscription> members;
    std::unordered_map<uint64_t,uint64_t> fighting_until,waiting_since;
    std::vector<uint64_t> entered,left,updates,players;

    void select(const InterestWorld& world,uint64_t self,uint64_t tick,const std::unordered_set<uint64_t>& online){
        entered.clear();left.clear();updates.clear();players.clear();
        const auto& rules=world.rules;
        const auto p=world.actors.at(world.indices.at(self)).p;
        std::vector<size_t> nearby;
        for(const auto& hit:world.grid.within(p,rules.leave_m,layer(Layer::actor))){
            if(auto it=world.indices.find(hit.id);it!=world.indices.end())nearby.push_back(it->second);
        }
        std::unordered_set<uint64_t> fighting;
        if(auto it=world.enemies.find(self);it!=world.enemies.end())fighting.insert(it->second.begin(),it->second.end());
        std::erase_if(fighting_until,[&](const auto& entry){return entry.second<tick;});
        for(auto [id,until]:fighting_until)fighting.insert(id);
        for(auto id:fighting)if(auto it=world.indices.find(id);it!=world.indices.end())nearby.push_back(it->second);
        struct Due{uint64_t id;unsigned period;uint64_t deadline;bool enemy;};
        std::vector<Due> due;
        std::unordered_set<uint64_t> retained;
        for(auto i:nearby){
            const auto& row=world.actors[i];
            const Vec3 offset=sub(p,row.p);
            const double distance2=dot(offset,offset);
            auto it=members.find(row.id);
            const bool fresh=it==members.end(),enemy=fighting.contains(row.id);
            if(!enemy&&distance2>(fresh?world.enter2:world.leave2))continue;
            if(!retained.insert(row.id).second)continue;
            const unsigned period=enemy||distance2<=world.near2?rules.near_ticks:
                                  distance2<=world.mid2?rules.mid_ticks:rules.far_ticks;
            const auto deadline=fresh?waiting_since.try_emplace(row.id,tick).first->second:it->second.sent+period;
            if(!fresh){
                it->second.period=period;
                it->second.fighting=enemy;
            }
            if(fresh||deadline<=tick||row.id==self)due.push_back({row.id,period,deadline,enemy});
        }
        for(const auto& [id,sub]:members)if(!retained.contains(id))left.push_back(id);
        for(auto id:left)members.erase(id);
        std::erase_if(waiting_since,[&](const auto& entry){return !retained.contains(entry.first);});
        // 交战目标优先一档时间，等待过久的更新仍能得到服务。
        const auto order=[&](const Due& row){
            const uint64_t bonus=row.enemy?rules.far_ticks:0;
            return std::tuple{row.id!=self,row.deadline-std::min(row.deadline,bonus),!row.enemy,row.period,row.id};
        };
        std::sort(due.begin(),due.end(),[&](const Due& a,const Due& b){return order(a)<order(b);});
        for(const auto& row:due){
            if(updates.size()>=rules.snapshot_rows)break;
            auto [it,fresh]=members.try_emplace(row.id);
            if(fresh){
                entered.push_back(row.id);
                waiting_since.erase(row.id);
            }
            it->second.period=row.period;
            it->second.fighting=row.enemy;
            // 对齐周期边界，五步档在偶数可靠帧中交替间隔四、六步。
            it->second.sent=tick-tick%row.period;
            updates.push_back(row.id);
        }
        for(const auto& [id,sub]:members)if(online.contains(id))players.push_back(id);
        std::sort(players.begin(),players.end());
    }
};
}
