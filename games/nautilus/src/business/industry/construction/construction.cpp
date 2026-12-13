#include "nautilus/business/industry/construction.hpp"
#include "gamekit/construction/construction.hpp"
#include <array>
#include <bitset>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::industry::construction {
namespace {
using terraforming::columns;
constexpr uint32_t count=columns*terraforming::rows;
using Cells=std::bitset<count>;

std::array<uint32_t,4> neighbors(uint32_t cell){
    return {cell%columns?cell-1:count,cell%columns+1<columns?cell+1:count,
            cell>=columns?cell-columns:count,cell+columns<count?cell+columns:count};
}

bool connected(const BuildingView& b){
    if(b.cells.empty()||b.cells.size()>=count||b.entrance>=count)return false;
    // 每个构件在四边中点各有一个插槽，与所有已拼上的邻居连接。
    namespace parts=gamekit::construction;
    const std::vector<parts::Socket> sockets{
        {1,{-.5,0,0}},{1,{.5,0,0}},{1,{0,-.5,0}},{1,{0,.5,0}}};
    parts::Structure structure;
    Cells placed;
    for(auto cell:b.cells){
        if(cell>=count||placed[cell]||cell==b.entrance)return false;
        const parts::Position p{double(cell%columns),double(cell/columns),b.base_cm/100.};
        if(placed.none()){
            if(!structure.add_foundation(cell+1,p,sockets))return false;
        }else{
            std::vector<parts::Connection> links;
            const auto adjacent=neighbors(cell);
            for(uint32_t i=0;i<adjacent.size();++i){
                const auto parent=adjacent[i];
                if(parent<count&&placed[parent])links.push_back({parent+1,i^1u,1,sockets[i].offset});
            }
            if(!structure.connect(cell+1,std::move(links),p,sockets))return false;
        }
        placed.set(cell);
    }
    for(auto cell:neighbors(b.entrance))if(cell<count&&placed[cell])return true;
    return false;
}

bool permitted(const AccessDecision& permit,uint64_t planet){
    return permit.allowed&&permit.request.actor&&permit.request.planet==planet&&
           permit.request.action==community::property::Action::build;
}

struct Layout {
    Cells occupied,entrances;
    bool add(const BuildingView& b,const TerrainView* terrain){
        if(occupied[b.entrance])return false;
        entrances.set(b.entrance);
        for(auto cell:b.cells){
            if(occupied[cell]||entrances[cell]||(terrain&&!terrain->supports(cell,b.base_cm)))return false;
            occupied.set(cell);
        }
        return true;
    }

    bool accessible(const TerrainView& terrain)const{
        // 从边界反向搜索，新增构件或积水不能封死原有入口。
        Cells reached;
        std::vector<uint32_t> queue;
        auto visit=[&](uint32_t cell){
            if(cell<count&&!occupied[cell]&&!reached[cell]&&terrain.passable(cell)){
                reached.set(cell);
                queue.push_back(cell);
            }
        };
        for(uint32_t i=0;i<count;++i){
            if(i<columns||i>=count-columns||i%columns==0||i%columns==columns-1)visit(i);
        }
        for(size_t i=0;i<queue.size();++i)for(auto adjacent:neighbors(queue[i]))visit(adjacent);
        return (entrances&~reached).none();
    }
};

bool fits(const std::map<uint64_t,BuildingView>& buildings,const TerrainView& terrain,
          const BuildingView* proposed=nullptr){
    Layout layout;
    if(proposed&&!layout.add(*proposed,&terrain))return false;
    for(const auto& [id,b]:buildings)
        if(b.planet==terrain.planet&&b.region_id==terrain.region_id&&!layout.add(b,&terrain))return false;
    return layout.entrances.none()||layout.accessible(terrain);
}
}

std::optional<Plan> Service::plan_build(const HomeCatalog& catalog,const TerrainView& terrain,uint32_t kind,
        const std::vector<uint32_t>& cells,uint32_t entrance,uint64_t revision,const AccessDecision& permit)const{
    const auto* def=catalog.building(kind);
    if(!def||!terrain.planet||!terraforming::valid_anchor(terrain.region_id)||!revision||revision!=terrain.revision||
       !permitted(permit,terrain.planet)||next_id_>=UINT64_MAX-1||cells.empty()||cells.size()>=count||
       terrain.heights_cm.size()!=count||terrain.volumes_m3.size()!=count||cells.front()>=count)return {};
    BuildingView b{next_id_,terrain.planet,permit.request.actor,terrain.region_id,kind,entrance,
                   terrain.heights_cm[cells.front()],cells};
    if(!connected(b)||!fits(buildings_,terrain,&b))return {};
    auto cost=catalog.recipes.at(def->kit_recipe).inputs;
    for(auto& item:cost){
        if(item.quantity>UINT32_MAX/cells.size())return {};
        item.quantity*=static_cast<uint32_t>(cells.size());
    }
    return Plan{std::move(b),revision,permit,std::move(cost)};
}

bool Service::commit(const Plan& plan,const HomeCatalog& catalog,const TerrainView& terrain,const AccessDecision& permit){
    const auto& b=plan.building;
    if(plan_build(catalog,terrain,b.kind,b.cells,b.entrance,plan.terrain_revision,permit)!=plan)return false;
    buildings_.emplace(b.id,b);
    ++next_id_;
    return true;
}

bool Service::remove(uint64_t id,uint64_t revision,const AccessDecision& permit,bool occupied){
    const auto it=buildings_.find(id);
    if(occupied||it==buildings_.end())return false;
    const auto& b=it->second;
    if(b.revision!=revision||!permitted(permit,b.planet)||b.owner!=permit.request.actor)return false;
    buildings_.erase(it);
    return true;
}

std::optional<BuildingView> Service::view(uint64_t id)const{
    if(auto it=buildings_.find(id);it!=buildings_.end())return it->second;
    return {};
}

std::vector<BuildingView> Service::buildings(uint64_t planet)const{
    std::vector<BuildingView> result;
    for(const auto& [id,b]:buildings_)if(b.planet==planet)result.push_back(b);
    return result;
}

bool Service::passable(const TerrainView& terrain,uint32_t cell)const{
    if(cell>=count||!terrain.passable(cell))return false;
    for(const auto& [id,b]:buildings_)
        if(b.planet==terrain.planet&&b.region_id==terrain.region_id&&
           std::ranges::find(b.cells,cell)!=b.cells.end())return false;
    return true;
}

bool Service::valid_for(const TerrainView& terrain)const{return fits(buildings_,terrain);}

bool Service::valid_for(const std::function<bool(uint64_t)>& valid_player,const terraforming::Service& land,
                        const HomeCatalog& catalog)const{
    std::map<std::pair<uint64_t,uint32_t>,Layout> layouts;
    for(const auto& [id,b]:buildings_){
        const auto* def=catalog.building(b.kind);
        if(!def||b.level>def->max_level||!valid_player(b.owner))return false;
        const auto terrain=land.view(b.planet,b.region_id);
        if(!terrain||!layouts[{b.planet,b.region_id}].add(b,&*terrain))return false;
    }
    for(const auto& [key,layout]:layouts)
        if(!layout.accessible(*land.view(key.first,key.second)))return false;
    return true;
}

bool Service::references(uint64_t player)const{
    return std::ranges::any_of(buildings_,[&](const auto& entry){return entry.second.owner==player;});
}

void Service::forget_planet(uint64_t planet){
    std::erase_if(buildings_,[&](const auto& entry){return entry.second.planet==planet;});
}

YAML::Node Service::save()const{
    YAML::Node result,rows(YAML::NodeType::Sequence);
    result["next_id"]=next_id_;
    for(const auto& [id,b]:buildings_){
        YAML::Node row;
        row["id"]=id;
        row["planet"]=b.planet;
        row["owner"]=b.owner;
        row["region_id"]=b.region_id;
        row["kind"]=b.kind;
        row["entrance"]=b.entrance;
        row["base_cm"]=b.base_cm;
        row["cells"]=b.cells;
        row["revision"]=b.revision;
        row["level"]=b.level;
        rows.push_back(row);
    }
    result["buildings"]=rows;
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    std::map<std::pair<uint64_t,uint32_t>,Layout> layouts;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=2||!snapshot["buildings"].IsSequence())return false;
        candidate.next_id_=snapshot["next_id"].as<uint64_t>();
        if(!candidate.next_id_||candidate.next_id_==UINT64_MAX)return false;
        for(const auto& row:snapshot["buildings"]){
            if(!row.IsMap()||row.size()!=10||row["cells"].size()>=count)return false;
            BuildingView b{row["id"].as<uint64_t>(),row["planet"].as<uint64_t>(),row["owner"].as<uint64_t>(),
                row["region_id"].as<uint32_t>(),row["kind"].as<uint32_t>(),row["entrance"].as<uint32_t>(),
                row["base_cm"].as<int32_t>(),row["cells"].as<std::vector<uint32_t>>(),
                row["revision"].as<uint64_t>(),row["level"].as<uint32_t>()};
            if(!b.id||b.id>=candidate.next_id_||!b.planet||!b.owner||!terraforming::valid_anchor(b.region_id)||
               !b.kind||!b.revision||b.revision==UINT64_MAX||!b.level||!connected(b)||
               !layouts[{b.planet,b.region_id}].add(b,nullptr)||!candidate.buildings_.emplace(b.id,b).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::industry::construction
