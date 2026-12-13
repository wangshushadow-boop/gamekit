#include "gamekit/access_control/access_control.hpp"
#include <limits>
#include <algorithm>
#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <yaml-cpp/yaml.h>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <unordered_set>
#include <set>

namespace nautilus {
namespace {
using Node=YAML::Node;
Node sequence(){return Node(YAML::NodeType::Sequence);}
void require(bool ok){if(!ok)throw std::runtime_error("宇宙存档数据无效");}
void keys(const Node& n,std::initializer_list<const char*> names,std::initializer_list<const char*> optional={}){
    require(n.IsMap());
    std::unordered_set<std::string> expected(names.begin(),names.end());
    for(auto key:optional)if(n[key])expected.insert(key);
    for(const auto& row:n)require(expected.erase(row.first.as<std::string>())==1);
    require(expected.empty());
}
uint64_t integer(const Node& n,uint64_t max=UINT64_MAX){
    require(n.IsScalar());
    const auto text=n.Scalar();uint64_t value=0;
    const auto result=std::from_chars(text.data(),text.data()+text.size(),value);
    require(result.ec==std::errc{}&&result.ptr==text.data()+text.size()&&value<=max);return value;
}
double number(const Node& n,double min,double max){
    require(n.IsScalar());const auto value=n.as<double>();require(std::isfinite(value)&&value>=min&&value<=max);return value;
}
Node vec(nautilus_vec3 p){auto n=sequence();n.push_back(p.x);n.push_back(p.y);n.push_back(p.z);return n;}
nautilus_vec3 vector(const Node& n){
    require(n.IsSequence()&&n.size()==3);
    nautilus_vec3 p{number(n[0],-1.001,1.001),number(n[1],-1.001,1.001),number(n[2],-1.001,1.001)};
    require(valid_unit(p));return p;
}
Node encode_placement(const ScenePlacement& placement){
    Node n;
    if(const auto* local=std::get_if<CartesianPose>(&placement)){
        require(local->valid());
        n["position_m"]=vec(local->position);n["forward"]=vec(local->forward);
        return n;
    }
    const auto& p=std::get<SurfacePose>(placement);
    require(valid_surface_placement(p));
    n["kind"]=static_cast<uint32_t>(SceneKind::surface);
    n["p"]=vec(p.pose.p);n["f"]=vec(p.pose.f);
    auto motion=n["motion"];const auto& m=p.motion;
    motion["height_m"]=m.height_m;motion["vertical_speed_mps"]=m.vertical_speed_mps;
    motion["support_offset_m"]=m.support_offset_m;motion["air_jump_ready"]=m.air_jump_ready;
    return n;
}
ScenePlacement decode_placement(const Node& n,SceneKind kind){
    if(kind!=SceneKind::surface){
        keys(n,{"position_m","forward"});
        const auto p=n["position_m"];require(p.IsSequence()&&p.size()==3);
        return CartesianPose{{number(p[0],-1e12,1e12),number(p[1],-1e12,1e12),number(p[2],-1e12,1e12)},vector(n["forward"])};
    }
    keys(n,{"kind","p","f","motion"});
    require(kind==SceneKind::surface&&integer(n["kind"])==static_cast<uint32_t>(kind));
    SurfacePose p{{vector(n["p"]),vector(n["f"])},{}};
    const auto m=n["motion"];keys(m,{"height_m","vertical_speed_mps","support_offset_m","air_jump_ready"});
    p.motion={number(m["height_m"],0,1e6),number(m["vertical_speed_mps"],-1e6,1e6),
        number(m["support_offset_m"],-1e6,1e6),m["air_jump_ready"].as<bool>()};
    require(valid_pose(p.pose));return p;
}
Node encode_drops(const GameHost& host,const std::map<EntityId,GameHost::Drop>& drops){
    auto out=sequence();
    for(const auto& [id,data]:drops){
        const auto owner=host.entity(id);
        require(owner&&owner->kind==EntityKind::drop&&host.directory().instances().contains(owner->instance_id));
        Node row;row["entity_id"]=id;row["instance_id"]=owner->instance_id;
        row["definition"]=data.definition;row["quantity"]=data.quantity;
        row["placement"]=encode_placement(data.placement);out.push_back(row);
    }
    return out;
}
Node encode_character(const GameHost& host,uint64_t id){
    const auto p=host.capture_character(id);
    require(p.entity_id==host.character_entity(id));
    Node n;n["character_id"]=id;n["entity_id"]=p.entity_id;
    n["definition_id"]=p.definition_id;n["faction"]=p.faction;n["gold"]=p.gold;n["hp"]=p.hp;
    n["bag_slots"]=p.bag_slots;n["bag_weight_g"]=p.bag_weight_g;
    if(p.stamina)n["stamina"]=*p.stamina;
    n["collection_mask"]=p.collection_mask;
    auto rewards=sequence();
    for(const auto& [quest_id,reward]:p.quest_rewards){
        Node row;row["quest_id"]=quest_id;row["item_definition_id"]=reward.item_definition_id;
        row["quantity"]=reward.quantity;row["claimed"]=reward.claimed;rewards.push_back(row);
    }
    n["quest_rewards"]=rewards;
    auto equipped=sequence();for(const auto& item:p.equipped){
        Node row;row["definition_id"]=item.definition_id;row["slot"]=item.slot;row["item_id"]=item.item_id;equipped.push_back(row);
    }
    n["equipped"]=equipped;
    auto names=sequence();for(const auto& name:p.bag_names)names.push_back(name);n["bag_names"]=names;
    auto stacks=sequence();for(const auto& item:p.stacks){
        Node row;row["definition_id"]=item.definition_id;row["quantity"]=item.quantity;
        row["bag_index"]=item.bag_index;row["slot_index"]=item.slot_index;row["item_id"]=item.item_id;stacks.push_back(row);
    }
    auto slots=sequence();for(auto gear:p.quickslots)slots.push_back(gear);n["quickslots"]=slots;
    n["stacks"]=stacks;return n;
}
CharacterData decode_character(const Node& n){
    keys(n,{"character_id","entity_id","definition_id","faction","gold","hp","equipped","collection_mask","quest_rewards","bag_names","stacks","quickslots","bag_slots","bag_weight_g"},{"stamina"});
    CharacterData p;p.entity_id=integer(n["entity_id"]);require(p.entity_id>0);
    require(n["definition_id"].IsScalar()&&n["faction"].IsScalar());
    p.definition_id=n["definition_id"].Scalar();p.faction=n["faction"].Scalar();
    p.gold=integer(n["gold"],9007199254740991ULL);
    p.bag_slots=static_cast<uint32_t>(integer(n["bag_slots"],UINT32_MAX));p.bag_weight_g=integer(n["bag_weight_g"]);
    require(p.bag_slots&&p.bag_weight_g);
    p.hp=number(n["hp"],0,std::numeric_limits<double>::max());
    p.collection_mask=static_cast<uint32_t>(integer(n["collection_mask"],collection_entries));
    const auto rewards=n["quest_rewards"];require(rewards.IsSequence());
    for(const auto& row:rewards){
        keys(row,{"quest_id","item_definition_id","quantity","claimed"});
        require(row["quest_id"].IsScalar()&&row["item_definition_id"].IsScalar());
        QuestReward reward{row["item_definition_id"].Scalar(),static_cast<uint32_t>(integer(row["quantity"],UINT32_MAX)),row["claimed"].as<bool>()};
        require(reward.quantity&&p.quest_rewards.emplace(row["quest_id"].Scalar(),std::move(reward)).second);
    }
    if(n["stamina"])p.stamina=number(n["stamina"],0,std::numeric_limits<float>::max());
    require(p.hp>0);
    const auto names=n["bag_names"];require(names.IsSequence()&&names.size()>0&&names.size()<=INT32_MAX);
    for(const auto& name:names){require(name.IsScalar());p.bag_names.push_back(name.Scalar());require(!p.bag_names.back().empty()&&p.bag_names.back().size()<NAUTILUS_BAG_NAME_BYTES);}
    if(const auto slots=n["quickslots"]){
        require(slots.IsSequence()&&slots.size()==p.quickslots.size());
        for(size_t i=0;i<p.quickslots.size();++i)p.quickslots[i]=integer(slots[i]);
    }
    std::unordered_set<uint64_t> item_ids;
    const auto equipped=n["equipped"];require(equipped.IsSequence()&&equipped.size()<=NAUTILUS_SLOT_COUNT);
    for(const auto& row:equipped){
        keys(row,{"definition_id","slot","item_id"});
        const auto id=integer(row["item_id"]);require(id&&item_ids.insert(id).second&&row["definition_id"].IsScalar());
        p.equipped.push_back({row["definition_id"].Scalar(),static_cast<uint32_t>(integer(row["slot"],NAUTILUS_SLOT_COUNT-1)),id});
    }
    const auto stacks=n["stacks"];require(stacks.IsSequence());
    for(const auto& row:stacks){
        keys(row,{"definition_id","quantity","bag_index","slot_index","item_id"});
        const auto id=integer(row["item_id"]);require(id&&item_ids.insert(id).second);
        require(row["definition_id"].IsScalar());
        p.stacks.push_back({row["definition_id"].Scalar(),static_cast<uint32_t>(integer(row["quantity"],UINT32_MAX)),
            static_cast<uint32_t>(integer(row["bag_index"],names.size()-1)),static_cast<uint32_t>(integer(row["slot_index"],UINT32_MAX)),id});
        require(p.stacks.back().quantity>0);
    }
    return p;
}
Node encode_generation(const PlanetGeneration& g){
    if(g.world.empty())return Node(YAML::NodeType::Null);
    Node n;
    n["world"]=g.world;n["actors"]=g.actors;
    const auto& t=g.terrain;
    auto terrain=n["terrain"];
    terrain["id"]=t.id;terrain["mountain_height_m"]=t.mountain_height_m;
    terrain["water_level"]=t.water_level;terrain["river_width"]=t.river_width;
    const auto& e=g.ecosystem;
    auto ecosystem=n["ecosystem"];
    ecosystem["id"]=e.id;ecosystem["tree"]=e.tree;
    ecosystem["wood_nodes"]=e.wood_nodes;ecosystem["scenery_stride"]=e.scenery_stride;
    return n;
}
PlanetGeneration decode_generation(const Node& n){
    if(n.IsNull())return {};
    keys(n,{"world","terrain","ecosystem","actors"});
    PlanetGeneration g{n["world"].as<std::string>(),n["actors"].as<std::string>(),
        read_terrain(n["terrain"]),read_ecosystem(n["ecosystem"])};
    require(!g.world.empty()&&!g.actors.empty());
    return g;
}
Node encode_job(const FacilityJobRecord& record){
    const auto& job=record.task;
    const auto& input=job.plan.inputs.at(0);
    const auto& output=job.plan.outputs.at(0);
    Node j;j["job_id"]=job.job_id;j["building_id"]=record.building_id;j["initiator"]=job.initiator;
    // 截止时间由冻结计划和调速时的工作量推算，读档后仍能继续调速。
    j["started_at_ms"]=job.started_at_ms;j["duration_ms"]=job.plan.duration_ms;j["revision"]=job.revision;
    j["speed"]=job.config.speed;j["elapsed_ms"]=job.elapsed_ms;j["completed_ms"]=job.completed_ms;
    j["recipe_id"]=job.plan.recipe_id;j["input_item"]=input.item;j["output_item"]=output.item;
    j["input_count"]=input.quantity;j["output_count"]=output.quantity;j["collective_output"]=record.collective_output;
    j["closed_at_ms"]=record.closed_at_ms;j["recipient"]=record.recipient;j["terminal"]=record.terminal;return j;
}
FacilityJobRecord decode_job(const Node& j){
    keys(j,{"job_id","building_id","initiator","started_at_ms","duration_ms","speed","elapsed_ms","completed_ms",
            "revision","recipe_id","input_item","output_item","input_count","output_count","collective_output","closed_at_ms","recipient","terminal"});
    FacilityJobRecord record;
    auto& job=record.task;
    job.job_id=integer(j["job_id"]);record.building_id=integer(j["building_id"]);job.initiator=integer(j["initiator"]);
    job.started_at_ms=integer(j["started_at_ms"],253402300799999ULL);
    job.config.speed=number(j["speed"],0.01,1000);
    job.elapsed_ms=integer(j["elapsed_ms"],253402300799999ULL);
    job.completed_ms=j["completed_ms"].as<long double>();
    job.revision=integer(j["revision"]);
    job.plan={j["recipe_id"].as<std::string>(),
        {{j["input_item"].as<std::string>(),static_cast<uint32_t>(integer(j["input_count"],UINT32_MAX))}},
        {{j["output_item"].as<std::string>(),static_cast<uint32_t>(integer(j["output_count"],UINT32_MAX))}},
        integer(j["duration_ms"],31536000000ULL)};
    require(job.valid()&&job.ready_at_ms()<=253402300799999ULL);
    record.collective_output=j["collective_output"].as<bool>();record.closed_at_ms=integer(j["closed_at_ms"],253402300799999ULL);
    record.recipient=integer(j["recipient"]);record.terminal=static_cast<uint32_t>(integer(j["terminal"],NAUTILUS_FACILITY_CANCELLED));return record;
}
Node encode_facility(const SavedFacility& facility){
    Node row;row["building_id"]=facility.building_id;
    if(facility.jobs.empty()){
        auto items=sequence();
        for(const auto& stack:facility.items){Node item;item["definition_id"]=stack.definition_id;item["quantity"]=stack.quantity;item["slot_index"]=stack.slot_index;item["item_id"]=stack.item_id;items.push_back(item);}
        row["items"]=items;
    }else{
        auto jobs=sequence();for(const auto& job:facility.jobs)jobs.push_back(encode_job(job));row["jobs"]=jobs;
    }
    return row;
}
SavedFacility decode_facility(const Node& row,const std::vector<nautilus_building>& buildings){
    SavedFacility facility;facility.building_id=integer(row["building_id"]);
    const auto found=std::find_if(buildings.begin(),buildings.end(),[&](const auto& b){return b.id==facility.building_id;});
    require(found!=buildings.end());
    if(row["items"]){
        keys(row,{"building_id","items"});const auto items=row["items"];require(items.IsSequence()&&items.size()>0);
        std::unordered_set<uint32_t> slots;
        for(const auto& item:items){
            keys(item,{"definition_id","quantity","slot_index","item_id"});require(item["definition_id"].IsScalar());
            StoredItem stack{item["definition_id"].Scalar(),static_cast<uint32_t>(integer(item["quantity"],UINT32_MAX)),
                static_cast<uint32_t>(integer(item["slot_index"],UINT32_MAX)),integer(item["item_id"],9007199254740991ULL)};
            require(stack.item_id&&!stack.definition_id.empty()&&stack.quantity&&slots.insert(stack.slot_index).second);facility.items.push_back(std::move(stack));
        }
    }else{
        keys(row,{"building_id","jobs"});const auto jobs=row["jobs"];require(jobs.IsSequence()&&jobs.size()>0&&jobs.size()<=128);
        for(const auto& job:jobs)facility.jobs.push_back(decode_job(job));
    }
    return facility;
}
Node encode_access(const SavedBuildingAccess& saved){
    const auto& access=saved.access;
    Node n;n["owner"]=access.owner;n["revision"]=access.revision;n["organization"]=access.organization;
    n["scope"]=static_cast<uint32_t>(access.scope);n["level"]=saved.level;
    auto grants=sequence();
    for(const auto& [id,rights]:access.grants){Node row;row["player_id"]=id;row["rights"]=rights;grants.push_back(row);}
    n["grants"]=grants;return n;
}
SavedBuildingAccess decode_access(uint64_t id,const Node& n){
    keys(n,{"owner","revision","organization","scope","level","grants"});
    SavedBuildingAccess saved;
    saved.building_id=id;saved.level=static_cast<uint32_t>(integer(n["level"],10));
    auto& a=saved.access;
    a.owner=integer(n["owner"]);a.organization=integer(n["organization"]);a.revision=integer(n["revision"]);
    a.scope=static_cast<acl::AccessScope>(integer(n["scope"],NAUTILUS_ASSET_SHARED));
    const auto grants=n["grants"];require(grants.IsSequence()&&grants.size()<=building_rules.max_grants);
    for(const auto& row:grants){
        keys(row,{"player_id","rights"});
        const auto rights=static_cast<uint32_t>(integer(row["rights"],UINT32_MAX));
        require(a.grants.emplace(integer(row["player_id"]),rights).second);
    }
    require(acl::AccessControl::valid(a,building_rules));
    return saved;
}
Node encode_progress(const PlanetProgress& p){
    Node n;n["saved_tick"]=p.saved_tick;n["friendship"]=p.friendship;n["merchant_gold"]=p.merchant_gold;
    n["merchant_berries"]=p.merchant_berries;n["merchant_seeds"]=p.merchant_seeds;n["merchant_tool_stock"]=p.merchant_tool_stock;
    auto spawns=sequence();
    for(const auto& actor:p.spawns){
        Node row;row["id"]=actor.id;row["kind"]=static_cast<uint32_t>(actor.kind);
        row["definition_id"]=actor.definition_id;row["faction"]=actor.faction;
        row["p"]=vec(actor.pose.p);row["f"]=vec(actor.pose.f);
        row["nest_p"]=vec(actor.nest.p);row["nest_f"]=vec(actor.nest.f);
        row["hp"]=actor.hp;row["stamina"]=actor.stamina;row["rest"]=actor.rest;
        spawns.push_back(row);
    }
    n["spawns"]=spawns;
    auto resource_ids=sequence();for(auto id:p.resource_ids)resource_ids.push_back(id);
    n["resource_ids"]=resource_ids;
    n["next_job_id"]=p.next_job_id;
    auto resources=sequence();for(auto ready:p.resource_ready)resources.push_back(ready);n["resource_ready"]=resources;
    auto bushes=sequence();for(const auto& b:p.bushes){Node row;row["id"]=b.id;row["p"]=vec(b.p);row["ready"]=b.ready;bushes.push_back(row);}n["bushes"]=bushes;
    auto buildings=sequence();for(const auto& b:p.buildings){Node row;row["id"]=b.id;row["kind"]=b.kind;row["p"]=vec(b.p);row["f"]=vec(b.f);buildings.push_back(row);}n["buildings"]=buildings;
    auto access=sequence();for(const auto& a:p.building_access){Node row;row["building_id"]=a.building_id;row["access"]=encode_access(a);access.push_back(row);}n["building_access"]=access;
    auto facilities=sequence();
    for(const auto& facility:p.facilities)facilities.push_back(encode_facility(facility));
    n["facilities"]=facilities;
    auto history=sequence();for(const auto& job:p.production_history)history.push_back(encode_job(job));n["production_history"]=history;
    return n;
}
PlanetProgress decode_progress(const Node& n,uint64_t tick){
    keys(n,{"saved_tick","friendship","merchant_gold","merchant_berries","merchant_seeds","merchant_tool_stock","resource_ids","spawns","next_job_id","resource_ready","bushes","buildings","building_access","facilities","production_history"});
    PlanetProgress p;
    p.saved_tick=integer(n["saved_tick"],tick);p.friendship=integer(n["friendship"],9007199254740991ULL);
    p.merchant_gold=integer(n["merchant_gold"],9007199254740991ULL);p.merchant_berries=static_cast<uint32_t>(integer(n["merchant_berries"],UINT32_MAX));
    p.merchant_seeds=static_cast<uint32_t>(integer(n["merchant_seeds"],UINT32_MAX));p.merchant_tool_stock=static_cast<uint32_t>(integer(n["merchant_tool_stock"],1));
    const auto spawns=n["spawns"];require(spawns.IsSequence()&&spawns.size()<=max_surface_spawns);
    for(const auto& row:spawns){
        keys(row,{"id","kind","definition_id","faction","p","f","nest_p","nest_f","hp","stamina","rest"});
        require(row["definition_id"].IsScalar()&&row["faction"].IsScalar());
        p.spawns.push_back({integer(row["id"]),static_cast<EntityKind>(integer(row["kind"],uint32_t(EntityKind::boss))),
            row["definition_id"].Scalar(),row["faction"].Scalar(),{vector(row["p"]),vector(row["f"])},
            {vector(row["nest_p"]),vector(row["nest_f"])},number(row["hp"],0,std::numeric_limits<float>::max()),
            number(row["stamina"],0,std::numeric_limits<float>::max()),number(row["rest"],0,std::numeric_limits<double>::max())});
    }
    const auto resource_ids=n["resource_ids"];require(resource_ids.IsSequence()&&resource_ids.size()==p.resource_ids.size());
    for(size_t i=0;i<p.resource_ids.size();++i)p.resource_ids[i]=integer(resource_ids[i]);
    p.next_job_id=integer(n["next_job_id"],9007199254740991ULL);require(p.next_job_id>0);
    const auto resources=n["resource_ready"];require(resources.IsSequence()&&resources.size()==p.resource_ready.size());
    for(size_t i=0;i<p.resource_ready.size();++i)p.resource_ready[i]=number(resources[i],0,std::numeric_limits<double>::max());
    const auto bushes=n["bushes"];require(bushes.IsSequence()&&bushes.size()>0&&bushes.size()<=4096);
    for(const auto& row:bushes){keys(row,{"id","p","ready"});p.bushes.push_back({vector(row["p"]),number(row["ready"],0,std::numeric_limits<double>::max()),integer(row["id"])});}
    const auto buildings=n["buildings"];require(buildings.IsSequence()&&buildings.size()<=128);std::unordered_set<uint64_t> ids;
    for(const auto& row:buildings){
        keys(row,{"id","kind","p","f"});
        const auto id=integer(row["id"]);const auto kind=static_cast<uint32_t>(integer(row["kind"],INT32_MAX));
        const auto pos=vector(row["p"]),forward=vector(row["f"]);
        require(id&&kind&&ids.insert(id).second&&valid_pose({pos,forward}));p.buildings.push_back({pos,forward,id,kind,0});
    }
    const auto access=n["building_access"];require(access.IsSequence()&&access.size()==buildings.size());
    std::unordered_set<uint64_t> access_ids;
    for(const auto& row:access){keys(row,{"building_id","access"});const auto id=integer(row["building_id"]);require(ids.contains(id)&&access_ids.insert(id).second);p.building_access.push_back(decode_access(id,row["access"]));}
    const auto facilities=n["facilities"];
    require(facilities.IsSequence()&&facilities.size()<=buildings.size());
    std::unordered_set<uint64_t> occupied;
    for(const auto& row:facilities){
        auto facility=decode_facility(row,p.buildings);
        require(occupied.insert(facility.building_id).second);
        p.facilities.push_back(std::move(facility));
    }
    const auto history=n["production_history"];require(history.IsSequence());
    for(const auto& row:history)p.production_history.push_back(decode_job(row));
    return p;
}
Node encode_instance(const InstanceRecord& s,const InstanceData& data){
    Node row;row["instance_id"]=s.id;row["scene_id"]=s.scene_id;row["activity"]=static_cast<uint32_t>(s.activity);
    if(const auto* surface=std::get_if<SurfaceInstanceData>(&data)){
        // 已生成地表必须连同进度保存，不能把活动实例的目录占位当作完整快照。
        require(surface->progress.has_value()==!surface->generation.world.empty());
        Node payload;payload["generation"]=encode_generation(surface->generation);
        payload["progress"]=surface->progress?encode_progress(*surface->progress):Node(YAML::NodeType::Null);row["data"]=payload;
    }else row["data"]=Node(YAML::NodeType::Null);
    return row;
}
Node encode_transaction(const GameHost::AssetTransaction& r){
    Node row;row["transaction_id"]=r.id;row["player_id"]=r.player;row["character_id"]=r.character;row["serial"]=r.serial;row["tick"]=r.tick;
    row["universe_id"]=r.address.universe_id;row["instance_id"]=r.address.instance_id;row["scope"]=static_cast<uint32_t>(r.scope);row["request"]=r.request;row["result"]=r.result;return row;
}
Node encode_location(uint64_t id,const CharacterLocation& l,bool resident,ControllerKind controller,DisconnectPolicy policy){
    Node row;row["character_id"]=id;row["universe_id"]=l.address.universe_id;row["instance_id"]=l.address.instance_id;
    row["placement"]=encode_placement(l.placement);
    if(controller==ControllerKind::player){resident=policy!=DisconnectPolicy::despawn;controller=policy==DisconnectPolicy::ai?ControllerKind::ai:ControllerKind::none;}
    row["resident"]=resident;row["controller"]=static_cast<uint32_t>(controller);return row;
}
void encode_organizations(Node& n,const OrganizationManager& manager){
    const auto state=manager.capture();
    auto organizations=sequence(),members=sequence(),invites=sequence();
    for(const auto& entry:state.leaders){
        Node row;row["id"]=entry.first;organizations.push_back(row);
    }
    for(const auto& [player,m]:state.members){
        Node row;row["player_id"]=player;row["organization"]=m.organization;
        row["rights"]=asset_rights(m.role);members.push_back(row);
    }
    for(const auto& [player,invite]:state.invitations){
        Node row;row["player_id"]=player;row["organization"]=invite.organization;invites.push_back(row);
    }
    n["organizations"]=organizations;n["organization_members"]=members;n["organization_invites"]=invites;
}
std::string emit(const Node& n){
    YAML::Emitter out;out.SetDoublePrecision(17);out<<n;
    if(!out.good())throw std::runtime_error("世界存档编码失败");return out.c_str();
}
}
std::string GameHost::save_delta(uint64_t player,bool simulation_assets,std::span<const uint64_t> selected)const{
    Node n;n["tick"]=tick_;n["binding_generation"]=generation_;n["world_id"]=world_identity_;n["next_item_id"]=item_ids_->next();
    n["next_entity_id"]=entities_->next();n["drops"]=encode_drops(*this,drops_);
    // 宿主持有的成员与职业进度跟随检查点及公会回执一起持久化。
    n["business"]=services_->save();
    auto scenes=sequence(),characters=sequence(),locations=sequence(),receipts=sequence();
    auto capture_scene=[&](uint64_t id){
        const auto& record=directory_.instances().at(id);
        scenes.push_back(encode_instance(record,scenes_.capture(id)));
    };
    auto capture_player=[&](uint64_t id){
        characters.push_back(encode_character(*this,id));
        if(const auto l=character_location(id)){
            const bool resident=residence(id).has_value();
            locations.push_back(encode_location(id,*l,resident,resident?runtime(l->address.instance_id).character_controller(id):ControllerKind::none,rules_.config().on_disconnect));
        }
    };
    if(player){
        const auto* r=asset_receipt(player);
        if(!r)throw std::logic_error("缺少待提交资产事务");
        receipts.push_back(encode_transaction(*r));
        // 组织命令只更新组织关系；背包、快捷栏和装备不捕获任何场景。
        if(r->scope==AssetWriteScope::organizations)encode_organizations(n,organizations());
        else{
            capture_player(r->character);
            if(r->scope==AssetWriteScope::character_and_scene)capture_scene(r->address.instance_id);
        }
    }else if(simulation_assets){
        std::set<uint64_t> instance_ids,character_ids;
        for(auto id:simulation_transactions_){const auto& r=asset_transactions_.at(id);receipts.push_back(encode_transaction(r));
            if(r.scope==AssetWriteScope::character_and_scene)instance_ids.insert(r.address.instance_id);
            character_ids.insert(r.character);}
        for(auto id:instance_ids)capture_scene(id);
        for(auto id:character_ids)capture_player(id);
    }else{
        const auto include=[&](uint64_t id){
            return !instance_busy(id)&&(selected.empty()||std::binary_search(selected.begin(),selected.end(),id));
        };
        scenes_.for_each_active([&](uint64_t id){if(include(id))capture_scene(id);});
        for(const auto& [id,c]:directory_.characters())if(auto at=residence(id);at&&include(at->instance_id))capture_player(id);
    }
    n["instances"]=scenes;n["characters"]=characters;n["character_locations"]=locations;n["asset_transactions"]=receipts;return emit(n);
}
std::string GameHost::save()const{
    scenes_.require_idle();
    return checkpoint();
}
std::string GameHost::checkpoint()const{
    // 记录独立实体与显式关系，不需要任何初始玩家、星球或活动场景。
    Node n;n["schema_version"]=23;n["directory_revision"]=directory_.revision();n["tick"]=tick_;n["binding_generation"]=generation_;n["world_id"]=world_identity_;n["next_item_id"]=item_ids_->next();
    n["next_entity_id"]=entities_->next();n["drops"]=encode_drops(*this,drops_);
    n["business"]=services_->save();
    auto universes=sequence();
    for(const auto& [id,v]:directory_.universes()){
        Node row;row["universe_id"]=id;row["seed"]=v.seed;
        row["galaxy_id"]=v.galaxy.id;row["black_hole_id"]=v.galaxy.black_hole_id;
        row["x"]=v.galaxy.x;row["y"]=v.galaxy.y;row["z"]=v.galaxy.z;
        universes.push_back(row);
    }
    n["universes"]=universes;
    auto planets=sequence();
    for(const auto& [id,p]:directory_.planets()){
        Node row;row["planet_id"]=id;row["seed"]=p.seed;row["planet_type_id"]=p.planet_type_id;
        row["public_access"]=p.public_access;row["abandoned"]=p.abandoned;planets.push_back(row);
    }
    n["planets"]=planets;
    auto definitions=sequence();
    for(const auto& [id,d]:directory_.definitions()){
        Node row;row["scene_id"]=id;row["kind"]=static_cast<uint32_t>(d.kind);
        row["allow_multiple"]=d.allow_multiple;definitions.push_back(row);
    }
    n["scene_definitions"]=definitions;
    auto scenes=sequence(),held_instances=sequence(),held_characters=sequence();
    for(const auto& [id,s]:directory_.instances()){
        if(instance_busy(id)){held_instances.push_back(id);continue;}
        scenes.push_back(encode_instance(s,scenes_.capture(id)));
    }
    n["instances"]=scenes;
    auto players=sequence();
    for(const auto& [id,p]:directory_.players()){
        Node row;row["player_id"]=id;row["login_key"]=p.login_key;players.push_back(row);
    }
    n["players"]=players;
    encode_organizations(n,organizations());
    auto transactions=sequence();for(const auto& [id,r]:asset_transactions_)transactions.push_back(encode_transaction(r));
    n["asset_transactions"]=transactions;
    auto characters=sequence();
    auto held=[&](uint64_t id){const auto at=residence(id);return at&&instance_busy(at->instance_id);};
    for(const auto& [id,c]:directory_.characters()){
        if(held(id))held_characters.push_back(id);
        else characters.push_back(encode_character(*this,id));
    }
    if(held_instances.size()){
        n["held_instances"]=held_instances;
        n["held_characters"]=held_characters;
    }
    n["characters"]=characters;
    Node relationships;
    auto placements=sequence();
    for(const auto& [id,p]:directory_.placements()){
        Node row;row["planet_id"]=id;row["universe_id"]=p.universe_id;row["x"]=p.x;row["y"]=p.y;row["z"]=p.z;placements.push_back(row);
    }
    relationships["planet_placements"]=placements;
    auto mounts=sequence();
    for(const auto& [id,m]:directory_.mounts()){
        Node row;row["instance_id"]=id;row["universe_id"]=m.universe_id;row["planet_id"]=m.planet_id;mounts.push_back(row);
    }
    relationships["instance_mounts"]=mounts;
    auto pairs=[&](const auto& values,const char* first,const char* second){
        auto rows=sequence();for(const auto& [a,b]:values){Node row;row[first]=a;row[second]=b;rows.push_back(row);}return rows;
    };
    relationships["planet_owners"]=pairs(directory_.owners(),"planet_id","player_id");
    relationships["character_owners"]=pairs(directory_.character_owners(),"character_id","player_id");
    relationships["home_planets"]=pairs(directory_.homes(),"player_id","planet_id");
    relationships["spawn_instances"]=pairs(directory_.spawns(),"universe_id","instance_id");
    auto locations=sequence();
    for(const auto& [id,c]:directory_.characters())if(!held(id))if(const auto l=character_location(id)){
        const bool resident=residence(id).has_value();
        locations.push_back(encode_location(id,*l,resident,resident?runtime(l->address.instance_id).character_controller(id):ControllerKind::none,rules_.config().on_disconnect));
    }
    relationships["character_locations"]=locations;n["relationships"]=relationships;
    if(local_){Node local;local["player_id"]=local_->player_id;local["character_id"]=local_->character_id;n["local_selection"]=local;}
    return emit(n);
}
std::unique_ptr<GameHost> GameHost::restore(const std::filesystem::path& root,std::string_view text,bool select_local){
    // 候选宿主完成全部记录、资产与关系校验后才由调用方发布。
    require(!text.empty());
    const auto docs=YAML::LoadAll(std::string(text));require(docs.size()==1);const auto n=docs.front();
    keys(n,{"schema_version","directory_revision","business","tick","binding_generation","world_id","next_item_id","next_entity_id","drops","universes","planets","scene_definitions","instances","players","characters","relationships","asset_transactions","organizations","organization_members","organization_invites"},{"local_selection"});
    require(integer(n["schema_version"])==23);
    const auto next_item=integer(n["next_item_id"],gamekit::inventory::ItemIdSequence::limit+1);
    const auto next_entity=integer(n["next_entity_id"],EntityRegistry::limit+1);require(next_entity);
    auto next=std::make_unique<GameHost>(root,next_item,next_entity);
    // 校验全世界持久实例唯一性及分配器水位，包括休眠场景。
    std::unordered_set<uint64_t> persisted_items;
    const auto register_item=[&](uint64_t item){require(item&&item<next_item&&persisted_items.insert(item).second);};
    next->tick_=integer(n["tick"],9007199254740991ULL);
    // 重启后实例会话号可能从头分配，控制代次必须跨重启递增。
    next->generation_=integer(n["binding_generation"]);
    next->world_identity_=n["world_id"].as<std::string>();require(next->world_identity_.size()==32&&next->world_identity_.find_first_not_of("0123456789abcdef")==std::string::npos);
    auto rows=[&](const Node& parent,const char* name){const auto list=parent[name];require(list.IsSequence());return list;};
    for(const auto& row:rows(n,"universes")){
        keys(row,{"universe_id","seed","galaxy_id","black_hole_id","x","y","z"});
        const auto galaxy=integer(row["galaxy_id"]),center=integer(row["black_hole_id"]);
        require(galaxy&&center&&next->directory_.add(UniverseRecord{integer(row["universe_id"]),integer(row["seed"]),
            {galaxy,center,row["x"].as<int64_t>(),row["y"].as<int64_t>(),row["z"].as<int64_t>()}}));
    }
    for(const auto& row:rows(n,"planets")){
        keys(row,{"planet_id","seed","planet_type_id","public_access","abandoned"});
        const bool public_access=row["public_access"].as<bool>(),abandoned=row["abandoned"].as<bool>();
        require(!(public_access&&abandoned));
        require(next->create_planet({integer(row["planet_id"]),static_cast<uint32_t>(integer(row["seed"],UINT32_MAX)),
            static_cast<uint32_t>(integer(row["planet_type_id"],UINT32_MAX)),public_access,abandoned}));
    }
    for(const auto& row:rows(n,"scene_definitions")){
        keys(row,{"scene_id","kind","allow_multiple"});
        require(next->define_scene({integer(row["scene_id"]),static_cast<SceneKind>(integer(row["kind"],3)),row["allow_multiple"].as<bool>()}));
    }
    std::vector<uint64_t> always;
    for(const auto& row:rows(n,"instances")){
        keys(row,{"instance_id","scene_id","activity","data"});
        InstanceRecord record{integer(row["instance_id"]),integer(row["scene_id"]),{}};
        require(next->directory_.definitions().contains(record.scene_id));
        const auto activity=static_cast<InstanceActivity>(integer(row["activity"],1));
        if(activity==InstanceActivity::always)always.push_back(record.id);
        const auto payload=row["data"];
        if(next->directory_.definitions().at(record.scene_id).kind==SceneKind::surface){
            keys(payload,{"generation","progress"});
            SurfaceInstanceData data;data.generation=decode_generation(payload["generation"]);
            require(payload["progress"].IsNull()==payload["generation"].IsNull());
            if(!payload["progress"].IsNull()){
                data.progress=decode_progress(payload["progress"],next->tick_);
                require(next->entities_->restore_surface(record.id,*data.progress));
                for(const auto& facility:data.progress->facilities)for(const auto& item:facility.items)register_item(item.item_id);
            }
            record.data=std::move(data);
        }else require(payload.IsNull());
        require(next->directory_.add(std::move(record)));
    }
    for(const auto& row:rows(n,"drops")){
        keys(row,{"entity_id","instance_id","definition","quantity","placement"});
        const auto id=integer(row["entity_id"]),owner=integer(row["instance_id"]);
        require(next->directory_.instances().contains(owner)&&row["definition"].IsScalar());
        Drop data{row["definition"].Scalar(),static_cast<uint32_t>(integer(row["quantity"],UINT32_MAX)),
                  decode_placement(row["placement"],next->directory_.kind(owner))};
        require(next->valid_drop(owner,data)&&next->entities_->restore(id,EntityKind::drop,owner));
        next->drops_.emplace(id,std::move(data));
    }
    for(const auto& row:rows(n,"players")){
        keys(row,{"player_id","login_key"});require(row["login_key"].IsScalar());
        require(next->create_player(integer(row["player_id"]),row["login_key"].Scalar()));
    }
    gamekit::organization::OrganizationSnapshot org_state;
    for(const auto& row:rows(n,"organizations")){
        keys(row,{"id"});const auto id=integer(row["id"]);
        require(next->directory_.players().contains(id)&&org_state.leaders.emplace(id,id).second);
    }
    for(const auto& row:rows(n,"organization_members")){
        keys(row,{"player_id","organization","rights"});
        const auto player=integer(row["player_id"]),org=integer(row["organization"]);
        const auto rights=static_cast<uint32_t>(integer(row["rights"],NAUTILUS_ASSET_ALL));
        require(next->directory_.players().contains(player)&&(player!=org||rights==NAUTILUS_ASSET_ALL));
        const gamekit::organization::Membership member{org,player==org?leader_role:rights};
        require(org_state.members.emplace(player,member).second);
    }
    for(const auto& row:rows(n,"organization_invites")){
        keys(row,{"player_id","organization"});const auto player=integer(row["player_id"]);
        const gamekit::organization::Invitation invite{integer(row["organization"])};
        require(next->directory_.players().contains(player)&&org_state.invitations.emplace(player,invite).second);
    }
    auto organizations=std::make_shared<OrganizationManager>(next->organizations().config());
    require(organizations->restore(std::move(org_state)));
    next->organizations_=organizations;
    next->scenes_.publish_organizations(organizations);
    uint64_t last_transaction=0,last_tick=0;
    for(const auto& row:rows(n,"asset_transactions")){
        keys(row,{"transaction_id","player_id","character_id","serial","tick","universe_id","instance_id","scope","request","result"});
        AssetTransaction transaction;
        transaction.id=integer(row["transaction_id"],9007199254740991ULL);
        transaction.player=integer(row["player_id"]);transaction.character=integer(row["character_id"]);
        transaction.serial=integer(row["serial"],9007199254740991ULL);transaction.tick=integer(row["tick"],next->tick_);
        transaction.address={integer(row["universe_id"],9007199254740991ULL),integer(row["instance_id"])};
        transaction.scope=static_cast<AssetWriteScope>(integer(row["scope"],static_cast<uint32_t>(AssetWriteScope::organizations)));
        require(transaction.serial||transaction.scope!=AssetWriteScope::organizations);
        transaction.request=row["request"].as<std::string>();transaction.result=static_cast<int32_t>(integer(row["result"],INT32_MAX));
        // 与 destroy_instance 的约束一致。实例可以卸载或改挂，回执引用的编号必须保留。
        require(transaction.id==++last_transaction&&transaction.tick>=last_tick&&transaction.character&&
            transaction.address.universe_id&&next->directory_.instances().contains(transaction.address.instance_id)&&
            !transaction.request.empty()&&transaction.request.size()<=200);
        require(!transaction.player||next->directory_.players().contains(transaction.player));
        if(transaction.serial){
            require(transaction.player);
            auto& index=next->asset_receipt_index_[transaction.player];
            require(transaction.serial==(index.empty()?1:index.rbegin()->first+1));
            index.emplace(transaction.serial,transaction.id);
        }else require(transaction.result==NAUTILUS_OK);
        last_tick=transaction.tick;
        const auto id=transaction.id;require(next->asset_transactions_.emplace(id,std::move(transaction)).second);
    }
    // 持久 ACL 和生产任务必须指向有效的玩家身份；星球归属不影响资产。
    for(const auto& [id,scene]:next->directory_.instances())if(const auto* surface=std::get_if<SurfaceInstanceData>(&scene.data);surface&&surface->progress){
        for(const auto& row:surface->progress->building_access){
            require(row.access.scope==acl::AccessScope::shared?organizations->contains(row.access.organization):
                next->directory_.players().contains(row.access.owner));
            for(const auto& [member,rights]:row.access.grants)require(next->directory_.players().contains(member));
        }
        for(const auto& row:surface->progress->facilities)for(const auto& job:row.jobs)require(next->directory_.players().contains(job.task.initiator));
        for(const auto& job:surface->progress->production_history)require(next->directory_.players().contains(job.task.initiator)&&next->directory_.players().contains(job.recipient));
    }
    for(const auto& row:rows(n,"characters")){
        const auto data=decode_character(row);
        for(const auto& item:data.equipped)register_item(item.item_id);
        for(const auto& item:data.stacks)register_item(item.item_id);
        require(next->add_character(integer(row["character_id"]),&data,false,data.entity_id));
    }
    for(const auto& [id,row]:next->asset_transactions_)require(next->directory_.characters().contains(row.character));
    const auto relationships=n["relationships"];
    keys(relationships,{"planet_placements","instance_mounts","planet_owners","character_owners","home_planets","spawn_instances","character_locations"});
    for(const auto& row:rows(relationships,"planet_placements")){
        keys(row,{"planet_id","universe_id","x","y","z"});const auto id=integer(row["planet_id"]);
        require(!next->directory_.placements().contains(id)&&next->place_planet(id,{integer(row["universe_id"]),
            row["x"].as<int64_t>(),row["y"].as<int64_t>(),row["z"].as<int64_t>()}));
    }
    for(const auto& row:rows(relationships,"instance_mounts")){
        keys(row,{"instance_id","universe_id","planet_id"});
        require(next->mount_instance(integer(row["instance_id"]),{integer(row["universe_id"]),integer(row["planet_id"])}));
    }
    for(const auto& row:rows(relationships,"planet_owners")){
        keys(row,{"planet_id","player_id"});const auto planet=integer(row["planet_id"]),player=integer(row["player_id"]);
        require(next->directory_.planets().contains(planet)&&!next->directory_.planets().at(planet).abandoned);
        require(next->directory_.owned_count(player)<next->rules_.config().max_owned_planets&&next->directory_.own_planet(planet,player));
    }
    for(const auto& row:rows(relationships,"home_planets")){
        keys(row,{"player_id","planet_id"});const auto player=integer(row["player_id"]);
        require(!next->directory_.home(player)&&next->directory_.set_home(player,integer(row["planet_id"])));
    }
    for(const auto& row:rows(relationships,"character_owners")){
        keys(row,{"character_id","player_id"});
        require(next->assign_character_owner(integer(row["player_id"]),integer(row["character_id"])));
    }
    for(const auto& row:rows(relationships,"spawn_instances")){
        keys(row,{"universe_id","instance_id"});const auto universe=integer(row["universe_id"]);
        require(!next->directory_.spawn(universe)&&next->set_spawn(universe,integer(row["instance_id"])));
    }
    std::vector<std::pair<uint64_t,ControllerKind>> residents;
    for(const auto& row:rows(relationships,"character_locations")){
        keys(row,{"character_id","universe_id","instance_id","placement","resident","controller"});
        const auto id=integer(row["character_id"]);
        const InstanceAddress address{integer(row["universe_id"]),integer(row["instance_id"])};
        require(next->directory_.characters().contains(id)&&next->directory_.valid_address(address));
        CharacterLocation l{address,decode_placement(row["placement"],next->directory_.kind(address.instance_id))};
        require(next->locations_.emplace(id,std::move(l)).second);
        const auto kind=static_cast<ControllerKind>(integer(row["controller"],1));
        if(row["resident"].as<bool>())residents.emplace_back(id,kind);
        else require(kind==ControllerKind::none);
    }
    for(auto id:always){
        // 恢复时不运行模拟，宿主装配采样器后激活常驻场景。
        next->directory_.set_activity(id,InstanceActivity::always);
    }
    for(const auto& [id,kind]:residents){
        const auto location=next->locations_.at(id);
        require(next->place_character(id,location.address,location.placement,kind));
    }
    if(n["local_selection"]){
        const auto local=n["local_selection"];keys(local,{"player_id","character_id"});
        const auto player=integer(local["player_id"]),character=integer(local["character_id"]);
        const auto location=next->character_location(character);
        // 服务端也校验保存的视图归属，但只有本地入口可以重建控制会话。
        require(location&&next->directory_.kind(location->address.instance_id)==SceneKind::surface&&
            next->rules_.can_control(next->directory_,player,character));
        if(select_local){
            require(next->attach_player(player,character,location->address).has_value());
            require(next->select_local_view(player));
        }
    }
    require(next->directory_.restore_revision(integer(n["directory_revision"])));
    require(next->services_->restore(n["business"]));
    next->entities_->finish_restore();
    return next;
}
}
