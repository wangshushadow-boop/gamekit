#include <limits>
#include <algorithm>
#include "nautilus/universe.hpp"
#include <yaml-cpp/yaml.h>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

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
Node encode_player(const PlayerData& p,uint64_t universe_id){
    Node n;n["universe_id"]=universe_id;n["player_id"]=p.player_id;n["home_planet_id"]=p.home_planet_id;n["scene_id"]=p.current_planet_id;
    n["gold"]=p.gold;n["p"]=vec(p.p);n["f"]=vec(p.f);n["hp"]=p.hp;
    if(p.stamina)n["stamina"]=*p.stamina;
    auto motion=n["motion"];
    motion["height_m"]=p.motion.height_m;motion["vertical_speed_mps"]=p.motion.vertical_speed_mps;
    motion["support_offset_m"]=p.motion.support_offset_m;motion["air_jump_ready"]=p.motion.air_jump_ready;
    n["collection_mask"]=p.collection_mask;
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
PlayerData decode_player(const Node& n,uint64_t universe_id){
    keys(n,{"universe_id","player_id","home_planet_id","scene_id","gold","p","f","hp","equipped","collection_mask","bag_names","stacks","quickslots"},{"stamina","motion"});
    require(integer(n["universe_id"])==universe_id);
    auto u32=[&](const char* k){return static_cast<uint32_t>(integer(n[k],UINT32_MAX));};
    PlayerData p{integer(n["player_id"]),integer(n["home_planet_id"]),integer(n["scene_id"]),integer(n["gold"],9007199254740991ULL),
        vector(n["p"]),vector(n["f"]),number(n["hp"],0,std::numeric_limits<double>::max()),u32("collection_mask")};
    if(const auto m=n["motion"]){
        keys(m,{"height_m","vertical_speed_mps","support_offset_m","air_jump_ready"});
        p.motion={number(m["height_m"],0,1e6),number(m["vertical_speed_mps"],-1e6,1e6),
            number(m["support_offset_m"],-1e6,1e6),m["air_jump_ready"].as<bool>()};
    }
    if(n["stamina"])p.stamina=number(n["stamina"],0,std::numeric_limits<float>::max());
    require(p.player_id&&p.current_planet_id&&p.hp>0&&valid_pose({p.p,p.f})&&p.collection_mask<=127);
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
    Node n;n["world"]=g.world;n["terrain"]=g.terrain;n["actors"]=g.actors;return n;
}
PlanetGeneration decode_generation(const Node& n){
    keys(n,{"world","terrain","actors"});
    return {n["world"].as<std::string>(),n["terrain"].as<std::string>(),n["actors"].as<std::string>()};
}
Node encode_facility(const SavedFacility& facility){
    Node row;
    row["building_id"]=facility.building_id;
    if(facility.task_id.empty()){
        auto items=sequence();
        for(const auto& stack:facility.items){
            Node item;
            item["definition_id"]=stack.definition_id;
            item["quantity"]=stack.quantity;
            item["slot_index"]=stack.slot_index;
            items.push_back(item);
        }
        row["items"]=items;
    }else{
        row["task_id"]=facility.task_id;
        row["ready_at_ms"]=facility.ready_at_ms;
    }
    return row;
}
SavedFacility decode_facility(const Node& row,const std::vector<nautilus_building>& buildings){
    SavedFacility facility;
    facility.building_id=integer(row["building_id"]);
    const auto found=std::find_if(buildings.begin(),buildings.end(),[&](const auto& b){
        return b.id==facility.building_id;
    });
    require(found!=buildings.end());
    if(found->kind==NAUTILUS_WAREHOUSE){
        keys(row,{"building_id","items"});
        const auto items=row["items"];
        require(items.IsSequence()&&items.size()>0);
        std::unordered_set<uint32_t> slots;
        for(const auto& item:items){
            keys(item,{"definition_id","quantity","slot_index"});
            require(item["definition_id"].IsScalar());
            StoredItem stack{item["definition_id"].Scalar(),
                static_cast<uint32_t>(integer(item["quantity"],UINT32_MAX)),
                static_cast<uint32_t>(integer(item["slot_index"],UINT32_MAX))};
            require(!stack.definition_id.empty()&&stack.quantity&&slots.insert(stack.slot_index).second);
            facility.items.push_back(std::move(stack));
        }
    }else{
        require(found->kind==NAUTILUS_FARMLAND||found->kind==NAUTILUS_FURNACE);
        keys(row,{"building_id","task_id","ready_at_ms"});
        require(row["task_id"].IsScalar());
        facility.task_id=row["task_id"].Scalar();
        // Unix 毫秒，最高支持公元 9999 年，拒绝溢出或负数。
        facility.ready_at_ms=integer(row["ready_at_ms"],253402300799999ULL);
        require(!facility.task_id.empty()&&facility.ready_at_ms>0);
    }
    return facility;
}
Node encode_progress(const PlanetProgress& p){
    Node n;n["saved_tick"]=p.saved_tick;n["friendship"]=p.friendship;n["merchant_gold"]=p.merchant_gold;
    n["merchant_berries"]=p.merchant_berries;n["merchant_seeds"]=p.merchant_seeds;n["merchant_tool_stock"]=p.merchant_tool_stock;
    n["next_building_id"]=p.next_building_id;
    auto resources=sequence();for(auto ready:p.resource_ready)resources.push_back(ready);n["resource_ready"]=resources;
    auto bushes=sequence();for(const auto& b:p.bushes){Node row;row["p"]=vec(b.p);row["ready"]=b.ready;bushes.push_back(row);}n["bushes"]=bushes;
    auto buildings=sequence();for(const auto& b:p.buildings){Node row;row["id"]=b.id;row["kind"]=b.kind;row["p"]=vec(b.p);row["f"]=vec(b.f);buildings.push_back(row);}n["buildings"]=buildings;
    auto facilities=sequence();
    for(const auto& facility:p.facilities)facilities.push_back(encode_facility(facility));
    n["facilities"]=facilities;
    return n;
}
PlanetProgress decode_progress(const Node& n,uint64_t tick){
    keys(n,{"saved_tick","friendship","merchant_gold","merchant_berries","merchant_seeds","merchant_tool_stock","next_building_id","resource_ready","bushes","buildings","facilities"});
    PlanetProgress p;
    p.saved_tick=integer(n["saved_tick"],tick);p.friendship=integer(n["friendship"],9007199254740991ULL);
    p.merchant_gold=integer(n["merchant_gold"],9007199254740991ULL);p.merchant_berries=static_cast<uint32_t>(integer(n["merchant_berries"],UINT32_MAX));
    p.merchant_seeds=static_cast<uint32_t>(integer(n["merchant_seeds"],UINT32_MAX));p.merchant_tool_stock=static_cast<uint32_t>(integer(n["merchant_tool_stock"],1));
    p.next_building_id=integer(n["next_building_id"],9007199254740992ULL);require(p.next_building_id>0);
    const auto resources=n["resource_ready"];require(resources.IsSequence()&&resources.size()==p.resource_ready.size());
    for(size_t i=0;i<p.resource_ready.size();++i)p.resource_ready[i]=number(resources[i],0,std::numeric_limits<double>::max());
    const auto bushes=n["bushes"];require(bushes.IsSequence()&&bushes.size()>0&&bushes.size()<=4096);
    for(const auto& row:bushes){keys(row,{"p","ready"});p.bushes.push_back({vector(row["p"]),number(row["ready"],0,std::numeric_limits<double>::max())});}
    const auto buildings=n["buildings"];require(buildings.IsSequence()&&buildings.size()<=128);std::unordered_set<uint64_t> ids;
    for(const auto& row:buildings){
        keys(row,{"id","kind","p","f"});
        const auto id=integer(row["id"],p.next_building_id-1);const auto kind=static_cast<uint32_t>(integer(row["kind"],NAUTILUS_FURNACE));
        const auto pos=vector(row["p"]),forward=vector(row["f"]);
        require(id&&kind&&ids.insert(id).second&&valid_pose({pos,forward}));p.buildings.push_back({pos,forward,id,kind,0});
    }
    const auto facilities=n["facilities"];
    require(facilities.IsSequence()&&facilities.size()<=buildings.size());
    std::unordered_set<uint64_t> occupied;
    for(const auto& row:facilities){
        auto facility=decode_facility(row,p.buildings);
        require(occupied.insert(facility.building_id).second);
        p.facilities.push_back(std::move(facility));
    }
    return p;
}
}
std::string Universe::save()const{
    Node n;n["universe_id"]=universe_id();n["schema_version"]=6;n["generator_version"]=1;n["universe_seed"]=config_.seed;
    n["initial_planet_id"]=initial_id_;n["initial_seed"]=initial_seed_;n["initial_style"]=initial_style_;n["tick"]=tick_;
    auto saved=offline_;
    for(const auto& [id,binding]:online_)saved.emplace(id,player_data(binding));
    auto player=hosting_?saved.at(player_id_):game().capture_player();
    player.home_planet_id=home_id_;
    n["player"]=encode_player(player,universe_id());
    for(const auto& [key,id]:characters_)n["characters"][key]=id;
    auto guests=sequence();
    for(const auto& [id,data]:saved)if(id!=player_id_)guests.push_back(encode_player(data,universe_id()));
    if(guests.size())n["guests"]=guests;
    auto rows=sequence();
    // 多颗星球共享同一组生成参数，存档只保存一份。
    std::vector<PlanetGeneration> generations;
    auto index=[&](const PlanetGeneration& g){
        auto it=std::find(generations.begin(),generations.end(),g);
        if(it!=generations.end())return size_t(it-generations.begin());
        generations.push_back(g);return generations.size()-1;
    };
    auto defaults=sequence();for(const auto& g:generation_defaults_)defaults.push_back(index(g));
    for(const auto& e:planets_){
        Node row;row["planet_id"]=e.data.planet_id;row["owner_id"]=e.data.owner_id;row["status"]=e.data.status;
        // 坐标和初始模板也写入存档用于验证，避免生成规则变动导致静默错位。
        row["x"]=e.data.x;row["y"]=e.data.y;row["z"]=e.data.z;row["style"]=e.data.style;row["seed"]=e.data.seed;
        if(auto live=scenes_.find(e.data.planet_id);live!=scenes_.end())row["progress"]=encode_progress(live->second->capture_planet(tick_));
        else if(e.progress)row["progress"]=encode_progress(*e.progress);
        else row["progress"]=Node(YAML::NodeType::Null);
        if(e.generation!=PlanetGeneration{})row["generation"]=index(e.generation);
        rows.push_back(row);
    }
    if(generations.size()>1||generations.front()!=PlanetGeneration{}){
        Node tuning;tuning["defaults"]=defaults;auto profiles=sequence();
        for(const auto& g:generations)profiles.push_back(encode_generation(g));
        tuning["profiles"]=profiles;n["generation"]=tuning;
    }
    n["planets"]=rows;YAML::Emitter out;out.SetDoublePrecision(17);out<<n;if(!out.good())throw std::runtime_error("宇宙存档编码失败");return out.c_str();
}
std::unique_ptr<Universe> Universe::restore(const std::filesystem::path& root,std::string_view text){
    // 读档先重建候选宇宙，不修改当前会话；仅接受有限大小的文本与确定性目录。
    require(!text.empty()&&text.size()<=8*1024*1024);
    const auto docs=YAML::LoadAll(std::string(text));require(docs.size()==1);const auto n=docs.front();
    keys(n,{"schema_version","universe_id","generator_version","universe_seed","initial_planet_id","initial_seed","initial_style","tick","player","planets"},{"generation","guests","characters"});
    require(integer(n["schema_version"])==6&&integer(n["generator_version"])==1);
    auto player=decode_player(n["player"],integer(n["universe_id"]));
    auto next=std::make_unique<Universe>(root,static_cast<uint32_t>(integer(n["initial_seed"],UINT32_MAX)),player.player_id,
        integer(n["initial_planet_id"]),static_cast<uint32_t>(integer(n["initial_style"],NAUTILUS_SNOW)));
    require(integer(n["universe_seed"])==next->config_.seed && integer(n["universe_id"])==next->universe_id());
    if(const auto list=n["guests"]){
        require(list.IsSequence());
        std::unordered_set<uint64_t> ids{player.player_id};
        for(const auto& entry:list){
            auto guest=decode_player(entry,next->universe_id());
            require(ids.insert(guest.player_id).second&&next->find(guest.current_planet_id));
            next->offline_.emplace(guest.player_id,std::move(guest));
        }
    }
    next->tick_=integer(n["tick"],9007199254740991ULL);next->home_id_=player.home_planet_id;next->current_id_=player.current_planet_id;
    if(const auto characters=n["characters"]){
        require(characters.IsMap());
        std::unordered_set<uint64_t> assigned;
        for(const auto& row:characters){
            const auto key=row.first.as<std::string>();
            const auto id=integer(row.second);
            require(valid_character_key(key) && (id==player.player_id||next->offline_.contains(id)) &&
                    assigned.insert(id).second && next->characters_.emplace(key,id).second);
        }
    }
    std::vector<PlanetGeneration> profiles;
    if(const auto tuning=n["generation"]){
        keys(tuning,{"defaults","profiles"});const auto list=tuning["profiles"],defaults=tuning["defaults"];
        require(list.IsSequence()&&list.size()>0&&defaults.IsSequence()&&defaults.size()==4);
        for(const auto& item:list)profiles.push_back(decode_generation(item));
        for(size_t i=0;i<4;++i)next->generation_defaults_[i]=profiles[integer(defaults[i],profiles.size()-1)];
    }
    const auto rows=n["planets"];require(rows.IsSequence()&&rows.size()==next->planets_.size());
    uint32_t owned=0;std::unordered_set<uint64_t> seen;
    for(const auto& row:rows){
        keys(row,{"planet_id","owner_id","status","x","y","z","style","seed","progress"},{"generation"});
        const auto id=integer(row["planet_id"]),owner=integer(row["owner_id"]),status=integer(row["status"],NAUTILUS_PUBLIC);
        auto* e=next->find(id);require(e&&seen.insert(id).second);
        require(row["x"].as<int64_t>()==e->data.x&&row["y"].as<int64_t>()==e->data.y&&row["z"].as<int64_t>()==e->data.z&&
            integer(row["style"])==e->data.style&&integer(row["seed"])==e->data.seed);
        require((status==NAUTILUS_PUBLIC)==(e->data.status==NAUTILUS_PUBLIC));
        if(status==NAUTILUS_PRIVATE){require(owner==player.player_id&&id==player.home_planet_id);++owned;}else require(owner==0);
        e->data.owner_id=owner;e->data.status=static_cast<uint32_t>(status);
        if(row["generation"]){require(!profiles.empty()&&!row["progress"].IsNull());e->generation=profiles[integer(row["generation"],profiles.size()-1)];}
        if(!row["progress"].IsNull())e->progress=decode_progress(row["progress"],next->tick_);
    }
    require(owned==(player.home_planet_id?1u:0u));
    auto* active=next->find(player.current_planet_id);require(active&&active->progress&&active->progress->saved_tick<=next->tick_);
    // 对休眠星球同样验证物品容量、地形、建筑位置与模板；不保留完整 Game 实例。
    for(auto& e:next->planets_)if(e.progress&&e.data.planet_id!=player.current_planet_id){
        PlayerData neutral{};neutral.player_id=player.player_id;neutral.current_planet_id=e.data.planet_id;
        // 不补算后再验证原始数据，避免损坏的恢复时间被截断而漏检。
        auto verify=std::make_unique<Game>(root,e.data.seed,player.player_id,e.data.planet_id,e.data.style,e.generation);
        neutral.hp=verify->snapshot().actors[0].max_health;
        neutral.equipped.push_back({"nautilus_tool",NAUTILUS_SLOT_MAIN_HAND,0});
        require(verify->restore_split(neutral,*e.progress));
    }
    // 离线角色可能分布于不同星球，装载时逐一校验其落点及随身资产。
    for(const auto& [id,guest]:next->offline_){
        const auto* entry=next->find(guest.current_planet_id);
        require(entry && entry->progress);
        next->activate(*entry,guest,&*entry->progress);
    }
    next->scenes_.clear();
    next->scenes_[player.current_planet_id]=next->activate(*active,player,&*active->progress);active->progress.reset();
    next->game().set_home_access(next->at_home());
    return next;
}
}
