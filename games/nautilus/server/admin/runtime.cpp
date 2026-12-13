#include "runtime.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <set>

namespace nautilus::lan {
namespace {
using YAML::Node;
void require(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
}
void fields(const Node& request,std::initializer_list<std::string_view> keys){
    std::set<std::string_view> allowed{"action","player"};
    allowed.insert(keys);
    for(const auto& pair:request)
        require(pair.first.IsScalar()&&pair.second.IsScalar()&&allowed.erase(pair.first.Scalar()),"调试参数重复、未知或类型不正确");
}
std::string word(const Node& input){
    require(input.IsScalar()&&!input.Scalar().empty(),"缺少调试参数");
    return input.Scalar();
}
template<class T=uint64_t> T number(const Node& input){
    const auto text=word(input);
    T value{};
    const auto end=text.data()+text.size();
    const auto result=std::from_chars(text.data(),end,value);
    require(result.ec==std::errc{}&&result.ptr==end&&std::isfinite(value),"调试数值格式错误或超出范围");
    return value;
}
void position(Node row,Vec3 p){
    row["x"]=p.x;
    row["y"]=p.y;
    row["z"]=p.z;
}
Node player_summary(const GameHost& world,const GameHost::Binding& binding){
    Node row;
    const auto instance=binding.address.instance_id;
    const auto& scene=world.instance_view(instance);
    const auto id=world.character_entity(binding.character_id);
    const auto data=world.capture_character(binding.character_id);
    row["player"]=binding.player_id;
    row["character"]=binding.character_id;
    row["entity"]=id;
    row["instance"]=instance;
    row["planet"]=world.directory().mounts().at(instance).planet_id;
    row["kind"]=static_cast<uint32_t>(scene.kind());
    row["hp"]=data.hp;
    row["gold"]=data.gold;
    position(row,spatial_position(world.character_location(binding.character_id)->placement));
    return row;
}
void inspect_character(Node out,const SceneRuntime& scene,const CharacterData& data){
    const auto stats=scene.attributes(data.entity_id);
    out["definition"]=data.definition_id;
    out["faction"]=data.faction;
    out["stamina"]=data.stamina.value_or(0);
    for(const auto& [key,value]:stats.value.effective_attributes.entries())out["attributes"][key]=value;
    out["bag_names"]=data.bag_names;
    out["inventory"]=Node(YAML::NodeType::Sequence);
    auto item=[&](uint64_t id,const std::string& name,uint32_t count,int64_t bag,uint32_t slot){
        Node row;
        row["id"]=id;
        row["definition"]=name;
        row["count"]=count;
        row["bag"]=bag;
        row["slot"]=slot;
        out["inventory"].push_back(row);
    };
    for(const auto& row:data.stacks)item(row.item_id,row.definition_id,row.quantity,row.bag_index,row.slot_index);
    for(const auto& row:data.equipped)item(row.item_id,row.definition_id,1,-1,row.slot);
    out["collection_mask"]=data.collection_mask;
    out["quests"]=Node(YAML::NodeType::Sequence);
    for(const auto& [id,mask]:scene.quest_requirements()){
        Node row;
        row["id"]=id;
        row["current"]=std::popcount(data.collection_mask&mask);
        row["target"]=std::popcount(mask);
        const auto reward=data.quest_rewards.find(id);
        row["completed"]=reward!=data.quest_rewards.end();
        row["claimed"]=reward!=data.quest_rewards.end()&&reward->second.claimed;
        if(reward!=data.quest_rewards.end()){
            row["definition"]=reward->second.item_definition_id;
            row["count"]=reward->second.quantity;
        }
        out["quests"].push_back(row);
    }
}
void inspect_surface(Node out,const GameHost& world,const GameHost::Binding& b){
    const auto& scene=world.surface_scene(b.address.instance_id);
    out["radius"]=scene.radius();
    out["weather"]=scene.weather().type;
    out["day_fraction"]=scene.day_fraction();
    std::vector<nautilus_actor> actors(scene.actor_count());
    scene.read_actors(actors);
    for(const auto& actor:actors){
        Node row;
        row["entity"]=actor.id;
        row["kind"]=static_cast<uint32_t>(world.entity(actor.id)->kind);
        row["definition"]=scene.attributes(actor.id).value.definition_id;
        row["hp"]=actor.hp;
        row["max_health"]=actor.max_health;
        position(row,actor.p);
        out["entities"].push_back(row);
    }
    for(const auto& building:scene.buildings()){
        Node row;
        row["building"]=building.id;
        row["kind"]=building.kind;
        position(row,building.p);
        row["jobs"]=Node(YAML::NodeType::Sequence);
        std::vector<nautilus_production_job> jobs;
        if(scene.player_production_jobs(b.session,building.id,jobs)==NAUTILUS_OK)for(const auto& job:jobs){
            Node view;
            view["id"]=job.job_id;
            view["phase"]=job.phase;
            view["started_at_ms"]=job.started_at_ms;
            view["ready_at_ms"]=job.ready_at_ms;
            view["claimable"]=bool(job.claimable);
            row["jobs"].push_back(view);
        }
        out["buildings"].push_back(row);
    }
}
Node inspect(const GameHost& world,const Node& request){
    fields(request,{});
    Node out;
    const auto& online=world.online_players();
    const auto selected=request["player"]?online.find(number(request["player"])):online.begin();
    require(!request["player"]||selected!=online.end(),"指定玩家不在线");
    if(selected!=online.end())out=player_summary(world,selected->second);
    out["tick"]=world.state().tick;
    for(auto name:{"players","entities","buildings","destinations"})out[name]=Node(YAML::NodeType::Sequence);
    for(const auto& [player,b]:online)out["players"].push_back(player_summary(world,b));
    if(selected==online.end())return out;
    const auto& b=selected->second;
    const auto universe=b.address.universe_id;
    auto destination=[&](uint64_t planet,uint64_t instance,SceneKind kind){
        if(!world.destination(universe,planet,instance,b.player_id))return;
        Node row;
        row["planet"]=planet;
        row["instance"]=instance;
        row["kind"]=static_cast<uint32_t>(kind);
        out["destinations"].push_back(row);
    };
    for(const auto& [planet,at]:world.directory().placements())
        if(at.universe_id==universe)destination(planet,0,SceneKind::surface);
    for(const auto& [instance,at]:world.directory().mounts())
        if(at.universe_id==universe)destination(0,instance,world.directory().kind(instance));
    const auto& scene=world.instance_view(b.address.instance_id);
    inspect_character(out,scene,world.capture_character(b.character_id));
    if(scene.kind()==SceneKind::surface)inspect_surface(out,world,b);
    return out;
}
void teleport(GameHost& world,const GameHost::Binding& b,const Node& request){
    if(request["instance"]||request["planet"]){
        fields(request,{"instance","planet"});
        require(!(request["instance"]&&request["planet"]),"只能指定一个旅行目的地");
        const auto planet=request["planet"]?number(request["planet"]):0;
        const auto instance=request["instance"]?number(request["instance"]):0;
        const auto target=world.destination(b.address.universe_id,planet,instance,b.player_id);
        require(target&&world.move_player(b,*target),"目标不存在、不允许旅行或场景交接失败");
        return;
    }
    fields(request,{"x","y","z"});
    const Vec3 p{number<double>(request["x"]),number<double>(request["y"]),number<double>(request["z"])};
    require(world.relocate_player(b,p),"坐标越界、地表方向无效或落点被占用");
}
}
Node debug_runtime(GameHost& world,const Node& request){
    require(world.idle(),"场景仍在模拟");
    require(request.IsMap(),"调试请求必须为对象");
    const auto action=word(request["action"]);
    if(action=="inspect")return inspect(world,request);
    const auto it=world.online_players().find(number(request["player"]));
    require(it!=world.online_players().end(),"指定玩家不在线");
    const auto b=it->second;
    Node out;
    if(action=="give"){
        fields(request,{"definition","count"});
        const auto count=number<uint32_t>(request["count"]);
        require(world.grant_item(b,word(request["definition"]),count),"物品定义或数量无效，或背包容量不足");
        out["message"]="物品已放入背包";
    }else if(action=="gold"){
        fields(request,{"count"});
        require(world.grant_gold(b,number(request["count"])),"金币数量或余额越界");
        out["message"]="金币已入账";
    }else if(action=="health"){
        fields(request,{"hp","entity"});
        const auto id=request["entity"]?number(request["entity"]):world.character_entity(b.character_id);
        require(world.set_health(b,id,number<double>(request["hp"])),"目标须为本人或同场存活的非玩家角色，生命须大于零且不超过上限");
        out["message"]="生命值已更新";
    }else if(action=="reset_quests"){
        fields(request,{});
        require(world.reset_quests(b),"任务无法重置");
        out["message"]="已重置探索任务和图鉴，保留已发物品";
    }else if(action=="teleport"){
        teleport(world,b,request);
        out["message"]="已传送";
    }else if(action=="time"){
        fields(request,{"tick"});
        require(world.advance_time(number(request["tick"])),"世界时钟只能向前推进至有效刻度");
        out["message"]="世界时钟已更新";
    }else{
        require(world.instance_view(b.address.instance_id).kind()==SceneKind::surface,"该操作仅适用于地表实例");
        auto& scene=world.surface_scene(b.address.instance_id);
        if(action=="weather"){
            fields(request,{"weather"});
            auto tick=scene.next_weather(world.state().tick,number<uint32_t>(request["weather"]));
            require(tick&&world.advance_time(*tick),"当前星球的天气周期中没有该天气");
            out["message"]="世界时钟已推进到目标天气";
        }else if(action=="spawn"){
            fields(request,{"definition"});
            const auto id=scene.spawn_actor(b.session,word(request["definition"]));
            require(id!=0,"非玩家角色定义无效、生成数量超限或附近没有空地");
            out["entity"]=id;
            out["message"]="已生成角色";
        }else if(action=="remove"){
            fields(request,{"entity"});
            require(scene.remove_actor(number(request["entity"])),"只能移除当前地表的非玩家角色");
            out["message"]="已移除角色";
        }else if(action=="build"){
            fields(request,{"kind","rotation"});
            const auto rotation=request["rotation"]?number<double>(request["rotation"]):0;
            const auto result=scene.create_building(b.session,number<uint32_t>(request["kind"]),rotation);
            require(result!=NAUTILUS_NEED_MATERIALS,"请先发放对应建筑套件");
            require(result==NAUTILUS_PLACED,"建筑无效、数量超限或前方没有可用空地");
            out["building"]=scene.buildings().back().id;
            out["message"]="已消耗套件并创建私人建筑";
        }else if(action=="production"){
            fields(request,{"building","start"});
            const auto mode=request["start"]?word(request["start"]):"false";
            require(mode=="true"||mode=="false","启动生产参数须为布尔值");
            const bool start=mode=="true";
            require(scene.update_production(b.session,number(request["building"]),start),"请检查设施距离、权限、原料与自己的生产队列");
            out["message"]=start?"生产任务已启动":"生产队列已完成，产物可领取";
        }else throw std::runtime_error("不支持的调试操作");
    }
    return out;
}
}
