#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <chrono>
#include <godot_cpp/variant/vector3.hpp>
#include "nautilus/planet_geometry.hpp"
#include "nautilus/rules/action_motion.hpp"
#include <vector>
#include <algorithm>
#include <cstring>
#include "tuning_yaml.hpp"
#include "wire_codec.hpp"

using namespace godot;
namespace {
Vector3 vec(nautilus_vec3 p) { return Vector3(p.x,p.y,p.z); }
bool same(nautilus_vec3 a,nautilus_vec3 b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
}

// 生命周期、类型转换及批量读取；不得在这里实现玩法规则。
class NautilusBridge : public RefCounted {
    GDCLASS(NautilusBridge, RefCounted)
    nautilus_context* ctx = nullptr;
    nautilus_motion_scene* prediction_scene = nullptr;
    // 复用 C ABI 读取缓冲；返回给脚本的 PackedArray 按值持有，不借用这些指针。
    mutable std::vector<nautilus_actor> actor_rows;
    mutable std::vector<nautilus_bush> bush_rows;
    mutable std::vector<nautilus_resource> resource_rows;
    mutable std::vector<nautilus_building> building_rows;
    mutable std::vector<nautilus_arrow> arrow_rows;
    mutable std::vector<nautilus_actor_combat_frame> combat_rows;
    mutable std::vector<nautilus_hurt_body> hurt_rows;
    // 紧凑帧只给表现层；果丛/资源 ready 在这里编码为 0/1（成熟/冷却）。
    mutable std::vector<nautilus_bush> last_bushes;
    mutable std::vector<nautilus_resource> last_resources;
    mutable std::vector<nautilus_building> last_buildings;
    mutable Array visual_bushes,visual_resources,visual_buildings;
    Callable pose_callback;
    mutable Dictionary gear_cache,gear_by_definition;
    mutable bool gear_loaded=false;
    void load_gears()const{
        if(gear_loaded)return;
        gear_cache.clear();gear_by_definition.clear();
        for(uint32_t i=1;i<=nautilus_gear_count(ctx);++i){
            nautilus_gear_info info{};if(nautilus_get_gear_info(ctx,i,&info)!=NAUTILUS_OK)continue;
            Dictionary row;row["definition"]=String::utf8(info.definition_id);row["name"]=String::utf8(info.name);
            row["visual"]=String::utf8(info.visual);row["icon"]=String::utf8(info.icon);row["blade"]=String::utf8(info.blade);
            row["projectile"]=bool(info.projectile);row["guard"]=bool(info.guard);row["attack"]=bool(info.attack);row["attack_socket"]=info.attack_socket;row["occupies_off_hand"]=bool(info.occupies_off_hand);row["gather"]=bool(info.gather);row["heavy"]=bool(info.heavy);row["slot"]=info.slot;
            nautilus_weapon_geometry shape{};
            if(nautilus_get_weapon_geometry(ctx,i,&shape)==NAUTILUS_OK){
                if(info.attack&&!info.projectile){
                    row["blade_a"]=vec(shape.blade_a);row["blade_b"]=vec(shape.blade_b);row["blade_radius"]=shape.blade_radius_m;
                }
                if(info.guard){
                    row["guard_center"]=vec(shape.guard_center);row["guard_half"]=vec(shape.guard_half);row["guard_socket"]=shape.guard_socket;
                }
                if(info.projectile)row["projectile_origin"]=vec(shape.projectile_origin);
            }
            gear_cache[i]=row;gear_by_definition[row["definition"]]=row;
        }
        gear_loaded=true;
    }
    Dictionary gear(uint32_t id)const{load_gears();return gear_cache.get(id,Dictionary{});}
    static int32_t sample_pose(void* user,const nautilus_pose_sample_request* q,nautilus_socket_frame* out){
        auto& self=*static_cast<NautilusBridge*>(user);
        if(!self.pose_callback.is_valid()||!self.gear_loaded)return -1;
        const Dictionary info=self.gear_cache.get(q->gear,Dictionary{});
        Dictionary row;row["actor_id"]=int64_t(q->actor_id);row["serial"]=int64_t(q->serial);
        row["action_direction"]=vec(q->action_direction);row["origin"]=vec(q->origin);row["forward"]=vec(q->forward);row["phase"]=q->phase;
        row["kind"]=q->kind;row["gear"]=q->gear;row["socket"]=q->socket;
        row["animation"]=String::utf8(q->animation);row["visual"]=info.get("visual",String());row["blade"]=info.get("blade",String());
        const Variant result=self.pose_callback.call(row);
        if(result.get_type()!=Variant::PACKED_VECTOR3_ARRAY)return -1;
        const PackedVector3Array values=result;if(values.size()!=4)return -1;
        const auto convert=[](Vector3 v){return nautilus_vec3{v.x,v.y,v.z};};
        *out={convert(values[0]),convert(values[1]),convert(values[2]),convert(values[3])};return 0;
    }
protected:
    Dictionary inspect_yaml(const String& source) const{return tuning_yaml::inspect(source);}
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("motion_scene_start","radius","gravity","terrain","scenery","resources"),&NautilusBridge::motion_scene_start);
        ClassDB::bind_method(D_METHOD("motion_scene_update","buildings","actors","resources"),&NautilusBridge::motion_scene_update);
        ClassDB::bind_method(D_METHOD("motion_scene_load_rules","root","revision"),&NautilusBridge::motion_scene_load_rules);
        ClassDB::bind_method(D_METHOD("motion_scene_restore_actor","revision","snapshot"),&NautilusBridge::motion_scene_restore_actor);
        ClassDB::bind_method(D_METHOD("motion_scene_actor_input","move","face","flags","command","target","item","continuous"),&NautilusBridge::motion_scene_actor_input);
        ClassDB::bind_method(D_METHOD("motion_scene_actor_aim","camera","direction"),&NautilusBridge::motion_scene_actor_aim);
        ClassDB::bind_method(D_METHOD("motion_scene_actor_frame"),&NautilusBridge::motion_scene_actor_frame);
        ClassDB::bind_method(D_METHOD("motion_scene_actor_step"),&NautilusBridge::motion_scene_actor_step);
        ClassDB::bind_method(D_METHOD("capture_actor_simulation"),&NautilusBridge::capture_actor_simulation);
        ClassDB::bind_static_method("NautilusBridge",D_METHOD("motion_step_seconds"),&nautilus_motion_step_seconds);
        ClassDB::bind_method(D_METHOD("gear_info","id"), &NautilusBridge::gear);
        ClassDB::bind_method(D_METHOD("inspect_yaml","source"),&NautilusBridge::inspect_yaml);
        ClassDB::bind_method(D_METHOD("tuning_error"),&NautilusBridge::tuning_error);
        ClassDB::bind_method(D_METHOD("apply_rules","root","path","validate_only"),&NautilusBridge::apply_rules,DEFVAL(false));
        ClassDB::bind_method(D_METHOD("battle_geometry","yaml"),&NautilusBridge::battle_geometry);
        ClassDB::bind_method(D_METHOD("enable_planet_physics"), &NautilusBridge::enable_planet_physics);
        ClassDB::bind_method(D_METHOD("start","root","seed","planet_type_id","planet_id","starter_kit"), &NautilusBridge::start, DEFVAL(1), DEFVAL(false));
        ClassDB::bind_method(D_METHOD("submit","walk","steer","flags","action"), &NautilusBridge::submit);
        ClassDB::bind_method(D_METHOD("set_aim_ray","origin","direction"),&NautilusBridge::set_aim_ray);
        ClassDB::bind_method(D_METHOD("submit_motion","movement","facing","flags","action","locked_id"), &NautilusBridge::submit_motion);
        ClassDB::bind_method(D_METHOD("bind_quickslot","slot","item_id"), &NautilusBridge::bind_quickslot);
        ClassDB::bind_method(D_METHOD("swap_quickslots","first","second"), &NautilusBridge::swap_quickslots);
        ClassDB::bind_method(D_METHOD("equip_item","id","target_slot"), &NautilusBridge::equip_item, DEFVAL(-1));
        ClassDB::bind_method(D_METHOD("unequip_slot","slot","bag","cell"), &NautilusBridge::unequip_slot, DEFVAL(-1), DEFVAL(-1));
        ClassDB::bind_method(D_METHOD("move_item","id","bag","cell"), &NautilusBridge::move_item, DEFVAL(-1));
        ClassDB::bind_method(D_METHOD("rename_bag","bag","name"), &NautilusBridge::rename_bag);
        ClassDB::bind_method(D_METHOD("advance","elapsed_ms"), &NautilusBridge::advance);
        ClassDB::bind_method(D_METHOD("set_profiling","enabled"), &NautilusBridge::set_profiling);
        ClassDB::bind_method(D_METHOD("performance"), &NautilusBridge::performance);
        ClassDB::bind_method(D_METHOD("set_focus_actor","id"), &NautilusBridge::set_focus_actor);
        ClassDB::bind_method(D_METHOD("lod"), &NautilusBridge::lod);
        ClassDB::bind_method(D_METHOD("pause_input"), &NautilusBridge::pause_input);
        ClassDB::bind_method(D_METHOD("snapshot"), &NautilusBridge::snapshot);
        ClassDB::bind_method(D_METHOD("frame_snapshot"), &NautilusBridge::frame_snapshot);
        ClassDB::bind_method(D_METHOD("construction_tool_equipped"), &NautilusBridge::construction_tool_equipped);
        ClassDB::bind_method(D_METHOD("build_options"), &NautilusBridge::build_options);
        ClassDB::bind_method(D_METHOD("building_preview","kind","rotation"), &NautilusBridge::building_preview);
        ClassDB::bind_method(D_METHOD("craft_building","kind"), &NautilusBridge::craft_building);
        ClassDB::bind_method(D_METHOD("place_building","kind","rotation","scope"), &NautilusBridge::place_building);
        ClassDB::bind_method(D_METHOD("remove_building","id"), &NautilusBridge::remove_building);
        ClassDB::bind_method(D_METHOD("home_process","kind"), &NautilusBridge::home_process);
        ClassDB::bind_method(D_METHOD("upgrade_building","id","revision"), &NautilusBridge::upgrade_building);
        ClassDB::bind_method(D_METHOD("building_access","id"), &NautilusBridge::building_access);
        ClassDB::bind_method(D_METHOD("set_building_access","id","scope","revision"), &NautilusBridge::set_building_access);
        ClassDB::bind_method(D_METHOD("grant_building_access","id","member","rights","revision"), &NautilusBridge::grant_building_access);
        ClassDB::bind_method(D_METHOD("facility","id"), &NautilusBridge::facility);
        ClassDB::bind_method(D_METHOD("facility_action","id","operation","item","quantity"), &NautilusBridge::facility_action);
        ClassDB::bind_method(D_METHOD("inventory_revision"), &NautilusBridge::inventory_revision);
        ClassDB::bind_method(D_METHOD("read_impacts"), &NautilusBridge::read_impacts);
        ClassDB::bind_method(D_METHOD("set_pose_sampler","callback"),&NautilusBridge::set_pose_sampler);
        ClassDB::bind_method(D_METHOD("terrain"), &NautilusBridge::terrain);
        ClassDB::bind_method(D_METHOD("scenery"), &NautilusBridge::scenery);
        ClassDB::bind_method(D_METHOD("inventory"), &NautilusBridge::inventory);
        ClassDB::bind_method(D_METHOD("planets"), &NautilusBridge::planets);
        ClassDB::bind_method(D_METHOD("travel","id","action"), &NautilusBridge::travel);
        ClassDB::bind_method(D_METHOD("save_data"), &NautilusBridge::save_data);
        ClassDB::bind_method(D_METHOD("restore_data","data"), &NautilusBridge::restore_data);
    }
public:
    // 仅做网络数据与 C ABI 类型转换；不执行动作准入或运动积分。
    static nautilus_vec3 motion_vector(Vector3 v){return {v.x,v.y,v.z};}
    static nautilus_vec3 motion_array(const Array& a){return {double(a[0]),double(a[1]),double(a[2])};}
    static bool read_obstacles(const Array& rows,std::vector<nautilus_motion_obstacle>& out,int columns){
        const bool building=columns==5;
        out.reserve(rows.size());
        for(int i=0;i<rows.size();++i){
            const Array row=rows[i];
            if(row.size()!=columns)return false;
            const Array p=row[building?2:0];
            if(p.size()!=3)return false;
            const auto id=columns==3?uint64_t{0}:uint64_t(int64_t(row[building?0:3]));
            out.push_back({motion_array(p),double(row[building?4:2]),uint32_t(int64_t(row[1])),id});
        }
        return true;
    }
    int motion_scene_start(double radius,double gravity,const Array& terrain,const Array& scenery,const Array& resources){
        std::vector<nautilus_terrain_sample> samples;
        samples.reserve(terrain.size());
        for(int i=0;i<terrain.size();++i){
            const Array row=terrain[i];if(row.size()!=2)return NAUTILUS_INVALID_ARGUMENT;
            samples.push_back({float(double(row[0])),uint32_t(int64_t(row[1]))});
        }
        std::vector<nautilus_motion_obstacle> statics,nodes;
        if(!read_obstacles(scenery,statics,3)||!read_obstacles(resources,nodes,4))return NAUTILUS_INVALID_ARGUMENT;
        nautilus_motion_scene* next=nullptr;
        const auto result=nautilus_motion_scene_create(radius,gravity,samples.data(),uint32_t(samples.size()),
            statics.data(),uint32_t(statics.size()),nodes.data(),uint32_t(nodes.size()),&next);
        if(result==NAUTILUS_OK){nautilus_motion_scene_destroy(prediction_scene);prediction_scene=next;}
        return result;
    }
    int motion_scene_update(const Array& buildings,const Array& actors,const Array& resources){
        std::vector<nautilus_motion_obstacle> blocks;
        if(!read_obstacles(buildings,blocks,5))return NAUTILUS_INVALID_ARGUMENT;
        std::vector<nautilus_motion_collider> nearby;
        nearby.reserve(actors.size());
        for(int i=0;i<actors.size();++i){
            const Array row=actors[i];if(row.size()!=11)return NAUTILUS_INVALID_ARGUMENT;
            const Array base=row[7],up=row[1];
            if(base.size()!=3||up.size()!=3)return NAUTILUS_INVALID_ARGUMENT;
            nearby.push_back({motion_array(base),motion_array(up),double(row[8]),double(row[9]),uint64_t(int64_t(row[0])),uint32_t(int(row[3])),uint32_t(int(row[4])),uint32_t(int(row[10]))});
        }
        std::vector<uint8_t> cooldowns;cooldowns.reserve(resources.size());
        for(int i=0;i<resources.size();++i){const int v=int(resources[i]);if(v<0||v>1)return NAUTILUS_INVALID_ARGUMENT;cooldowns.push_back(uint8_t(v));}
        return nautilus_motion_scene_world(prediction_scene,blocks.data(),uint32_t(blocks.size()),
            nearby.data(),uint32_t(nearby.size()),cooldowns.data(),uint32_t(cooldowns.size()));
    }
    int motion_scene_load_rules(const String& root,int64_t revision){
        return revision>0?nautilus_motion_scene_load_rules(prediction_scene,root.utf8().get_data(),uint64_t(revision)):NAUTILUS_INVALID_ARGUMENT;
    }
    int motion_scene_restore_actor(int64_t revision,const String& snapshot){
        return revision>0?nautilus_motion_scene_restore_actor(prediction_scene,uint64_t(revision),snapshot.utf8().get_data()):NAUTILUS_INVALID_ARGUMENT;
    }
    int motion_scene_actor_input(Vector3 move,Vector3 face,int64_t flags,int64_t command,int64_t target,int64_t item,bool continuous){
        if(flags<0||flags>63||command<0||command>UINT32_MAX||target< -1||item<0)return NAUTILUS_INVALID_ARGUMENT;
        return nautilus_motion_scene_actor_input(prediction_scene,motion_vector(move),motion_vector(face),
            uint32_t(flags),uint32_t(command),uint64_t(target),uint64_t(item),uint32_t(continuous));
    }
    int motion_scene_actor_aim(Vector3 camera,Vector3 direction){return nautilus_motion_scene_actor_aim(prediction_scene,motion_vector(camera),motion_vector(direction));}
    String capture_actor_simulation(){
        const char* bytes=nullptr;uint32_t size=0;
        if(nautilus_capture_actor_simulation(ctx,&bytes,&size)!=NAUTILUS_OK)return {};
        return String::utf8(bytes,size);
    }
    static Dictionary actor_prediction_frame(const nautilus_motion_state& m,const nautilus_actor_combat_frame& f){
        Dictionary result,combat;
        result["p"]=vec(m.p);result["f"]=vec(m.f);result["foot"]=vec(f.world_origin);
        result["height"]=m.height_m;result["vertical_speed"]=m.vertical_speed_mps;
        result["air_jump_ready"]=bool(m.air_jump_ready);result["air_jump_press"]=bool(m.air_jump_press);
        result["jump_charge"]=m.jump_charge_s;result["dodge_command"]=m.dodge_command;
        result["dodge_elapsed"]=m.dodge_elapsed_s;result["dodge_serial"]=int64_t(m.dodge_serial);
        combat["id"]=int64_t(f.id);combat["serial"]=int64_t(f.serial);
        combat["world_origin"]=vec(f.world_origin);combat["height_m"]=f.height_m;
        combat["evade_direction"]=vec(f.evade_direction);combat["action_direction"]=vec(f.action_direction);
#define FIELD(name) combat[#name]=f.name
        FIELD(stance);FIELD(stage);FIELD(flags);FIELD(gear);FIELD(moving);FIELD(dodge_phase);FIELD(switch_phase);
        FIELD(elapsed_s);FIELD(duration_s);FIELD(windup_s);FIELD(active_s);FIELD(charge);FIELD(prepare);FIELD(jump);
        FIELD(pose_phase);FIELD(guard_phase);FIELD(guard_gear);FIELD(primary_gear);FIELD(primary_binding);
        FIELD(secondary_gear);FIELD(secondary_binding);
#undef FIELD
        combat["animation"]=String::utf8(f.animation);combat["guard_animation"]=String::utf8(f.guard_animation);
        combat["aim_animation"]=String::utf8(f.aim_animation);combat["switch_animation"]=String::utf8(f.switch_animation);
        Array gears;for(auto id:f.gears)gears.append(id);combat["gears"]=gears;
        result["combat"]=combat;
        return result;
    }
    Dictionary motion_scene_actor_frame(){
        nautilus_motion_state motion{};nautilus_actor_combat_frame frame{};
        if(nautilus_motion_scene_actor_frame(prediction_scene,&motion,&frame)!=NAUTILUS_OK)return {};
        return actor_prediction_frame(motion,frame);
    }
    Dictionary motion_scene_actor_step(){
        nautilus_motion_state motion{};nautilus_actor_combat_frame frame{};
        if(nautilus_motion_scene_actor_step(prediction_scene,&motion,&frame)!=NAUTILUS_OK)return {};
        uint32_t count=0;
        if(nautilus_motion_scene_actor_results(prediction_scene,nullptr,0,&count)!=NAUTILUS_OK)return {};
        std::vector<nautilus_action_result> rows(count);
        if(count&&nautilus_motion_scene_actor_results(prediction_scene,rows.data(),count,&count)!=NAUTILUS_OK)return {};
        Array results;
        for(const auto& row:rows){
            Dictionary entry;
            entry["command"]=row.command;entry["decision"]=row.decision;entry["phase"]=row.phase;
            entry["target"]=int64_t(row.target);entry["serial"]=int64_t(row.serial);
            results.append(entry);
        }
        auto value=actor_prediction_frame(motion,frame);value["requests"]=results;
        return value;
    }
    ~NautilusBridge() override { nautilus_motion_scene_destroy(prediction_scene);nautilus_destroy(ctx); }
    String tuning_error()const{return String::utf8(nautilus_tuning_error(ctx));}
    int apply_rules(const String& root,const String& path,bool validate_only){auto result=nautilus_apply_rules(ctx,root.utf8().get_data(),path.utf8().get_data(),validate_only);
        if(!validate_only&&result==NAUTILUS_OK&&(path=="config/items.yaml"||path=="config/battle.yaml"||
           path.begins_with("config/definitions/items/")||path.begins_with("config/definitions/abilities/"))){
            gear_loaded=false;
            load_gears();
        }
        return result;}
    // Godot 表现只需要权威战斗配置中的几何子树，复用 yaml-cpp 读取嵌套映射和向量。
    static Variant geometry_value(const YAML::Node& node){
        if(node.IsMap()){
            Dictionary result;
            for(const auto& row:node)result[String::utf8(row.first.Scalar().c_str())]=geometry_value(row.second);
            return result;
        }
        if(node.IsSequence()){
            Array result;
            for(const auto& row:node)result.push_back(geometry_value(row));
            return result;
        }
        double number{};
        if(YAML::convert<double>::decode(node,number))return number;
        return String::utf8(node.Scalar().c_str());
    }
    Dictionary battle_geometry(const String& source)const{
        try{
            auto node=YAML::Load(source.utf8().get_data())["combat"]["geometry"];
            if(node.IsMap())return geometry_value(node);
        }catch(const YAML::Exception&){}
        return {};
    }
    int enable_planet_physics(){return nautilus_enable_planet_physics(ctx);}
    int start(const String& root, int64_t seed, int64_t planet_type_id, int64_t planet_id, bool starter_kit) {
        gear_loaded=false;
        if(ctx || seed<0 || seed>UINT32_MAX || planet_id<1) return NAUTILUS_INVALID_ARGUMENT;
        if(planet_type_id<0||planet_type_id>UINT32_MAX)return NAUTILUS_INVALID_ARGUMENT;
        const auto result=nautilus_create_universe(root.utf8().get_data(),uint32_t(seed),1,planet_id,uint32_t(planet_type_id),starter_kit?1u:0u,&ctx);
        return result;
    }
    int bind_quickslot(int slot,int64_t item){return item<0?NAUTILUS_INVALID_ARGUMENT:nautilus_bind_quickslot_item(ctx,slot,uint64_t(item));}
    int swap_quickslots(int first,int second){return nautilus_swap_quickslots(ctx,first,second);}
    int equip_item(int64_t id,int target_slot){return id>0?nautilus_equip_item(ctx,uint64_t(id),target_slot):NAUTILUS_INVALID_ARGUMENT;}
    int unequip_slot(int slot,int bag,int cell){return slot>=0&&cell>=-1?nautilus_unequip_slot(ctx,uint32_t(slot),bag,uint32_t(cell)):NAUTILUS_INVALID_ARGUMENT;}
    int move_item(int64_t id,int bag,int cell){return id>0&&bag>=0&&cell>=-1?nautilus_move_item(ctx,uint64_t(id),uint32_t(bag),uint32_t(cell)):NAUTILUS_INVALID_ARGUMENT;}
    int rename_bag(int bag,const String& name){return bag>=0?nautilus_rename_bag(ctx,uint32_t(bag),name.utf8().get_data()):NAUTILUS_INVALID_ARGUMENT;}
    int submit(int walk,int steer,int flags,int action) {
        return nautilus_submit_input(ctx,walk,steer,flags,action);
    }
    int set_aim_ray(Vector3 origin,Vector3 direction){
        return nautilus_set_aim_ray(ctx,{origin.x,origin.y,origin.z},{direction.x,direction.y,direction.z});
    }
    int submit_motion(Vector3 movement,Vector3 facing,int flags,int action,int64_t locked_id) {
        return nautilus_submit_motion(ctx,{movement.x,movement.y,movement.z},{facing.x,facing.y,facing.z},flags,action,locked_id);
    }
    int set_focus_actor(int64_t id){return id>=0?nautilus_set_focus_actor(ctx,uint64_t(id)):NAUTILUS_INVALID_ARGUMENT;}
    Dictionary lod()const{
        nautilus_lod_state s{};Dictionary d;
        if(nautilus_get_lod(ctx,&s)!=NAUTILUS_OK)return d;
        Array counts;for(auto n:s.counts)counts.append(n);
        d["counts"]=counts;d["far_updates"]=int64_t(s.far_updates);d["far_deferred"]=int64_t(s.far_deferred);
        Dictionary a;a["enabled"]=s.animation_enabled!=0;a["near_hz"]=s.animation_near_hz;a["far_hz"]=s.animation_far_hz;
        a["near_m"]=s.animation_near_m;a["far_m"]=s.animation_far_m;a["hysteresis_m"]=s.animation_hysteresis_m;a["budget_ms"]=s.animation_budget_ms;
        d["animation"]=a;return d;
    }
    int set_profiling(bool enabled){return nautilus_set_profiling(ctx,enabled?1u:0u);}
    Dictionary performance() const{
        nautilus_performance_state p{};Dictionary d;
        if(nautilus_get_performance(ctx,&p)!=NAUTILUS_OK)return d;
        d["steps"]=p.steps;d["input_ms"]=p.input_ms;d["backlog_ms"]=p.backlog_ms;d["dropped_ms"]=p.dropped_ms;
        d["queries"]=int64_t(p.spatial_queries);d["candidates"]=int64_t(p.spatial_candidates);
        d["full_candidates"]=int64_t(p.spatial_full_candidates);d["decisions"]=int64_t(p.ai_decisions);
        d["perceptions"]=int64_t(p.ai_perceptions);d["rebuilds"]=int64_t(p.obstacle_rebuilds);
        Array phases;for(double ms:p.phase_ms)phases.append(ms);d["phases"]=phases;
        return d;
    }
    int advance(double ms) {
        uint32_t steps=0;
        const auto result=nautilus_update(ctx,ms,&steps);
        return result==NAUTILUS_OK?int(steps):-result;
    }
    int pause_input() { return nautilus_pause(ctx); }
    int set_pose_sampler(const Callable& callback){
        load_gears();pose_callback=callback;
        return nautilus_set_pose_sampler(ctx,callback.is_valid()?sample_pose:nullptr,this);
    }
    // 结构化事件按固定容量批量读出；与快照分离，UI 重绘不会再次触发命中。
    Array read_impacts() {
        nautilus_impact rows[256]{};uint32_t count=0;Array out;
        if(nautilus_read_impacts(ctx,rows,256,&count)!=NAUTILUS_OK)return out;
        for(uint32_t i=0;i<count;++i){
            const auto& e=rows[i];Dictionary d;
            d["event_id"]=int64_t(e.event_id);d["tick"]=int64_t(e.tick);
            d["attacker_id"]=int64_t(e.attacker_id);d["target_id"]=int64_t(e.target_id);
            d["p"]=vec(e.p);d["direction"]=vec(e.direction);d["contact_world"]=vec(e.contact_world);d["damage"]=e.damage;
            d["flags"]=e.flags;d["attacker_kind"]=e.attacker_kind;d["target_kind"]=e.target_kind;d["gear"]=e.gear;
            out.append(d);
        }
        return out;
    }
    int64_t inventory_revision() const{
        uint64_t revision=0;return nautilus_get_inventory_revision(ctx,&revision)==NAUTILUS_OK?int64_t(revision):-1;
    }
    Dictionary snapshot() const {return snapshot_impl(false);}
    Dictionary frame_snapshot() const {return snapshot_impl(true);}
    Dictionary snapshot_impl(bool compact) const {
        nautilus_snapshot s{}; nautilus_player_attributes a{}; nautilus_home_state h{};
        nautilus_planet_state p{}; nautilus_universe_state u{}; nautilus_shop_state shop{};
        if(nautilus_get_snapshot(ctx,&s)||nautilus_get_player_attributes(ctx,&a)||
           nautilus_get_home(ctx,&h)||nautilus_get_planet(ctx,&p)||nautilus_get_universe(ctx,&u)||
           nautilus_get_shop(ctx,&shop)) return {};
        Dictionary d, attr, market; Array actors,bushes,resources,buildings;
        d["tick"]=int64_t(s.tick); d["universe_tick"]=int64_t(u.tick); d["radius"]=s.radius; d["height"]=s.height;
        nautilus_quickbar bar{};nautilus_instance_quickbar instances{};
        if(nautilus_get_quickbar(ctx,&bar)!=NAUTILUS_OK||nautilus_get_instance_quickbar(ctx,&instances)!=NAUTILUS_OK)return {};
        PackedInt64Array slots;Array slot_info;
        for(size_t i=0;i<NAUTILUS_QUICKSLOT_COUNT;++i){slots.append(int64_t(instances.slots[i]));slot_info.append(gear(bar.slots[i]));}
        Dictionary quick;quick["slots"]=slots;quick["held"]=bar.held;quick["pending"]=bar.pending;
        quick["held_item"]=int64_t(instances.held);quick["off_hand_item"]=int64_t(instances.off_hand);quick["pending_item"]=int64_t(instances.pending);
        quick["slot_info"]=slot_info;quick["held_info"]=gear(bar.held);
        quick["phase"]=instances.phase;d["quickbar"]=quick;
        uint32_t equipped[NAUTILUS_SLOT_COUNT]{};
        if(nautilus_get_equipped_gears(ctx,equipped,NAUTILUS_SLOT_COUNT)!=NAUTILUS_OK)return {};
        Array visuals;
        for(uint32_t slot=0;slot<NAUTILUS_SLOT_COUNT;++slot)if(equipped[slot]&&!(slot==NAUTILUS_SLOT_OFF_HAND&&bool(gear(equipped[0]).get("occupies_off_hand",false))))visuals.append(gear(equipped[slot]).get("visual",String()));
        d["equipment_visuals"]=visuals;d["guard_capable"]=false;
        nautilus_attack_state attack{};
        if(nautilus_get_attack_state(ctx,&attack)!=NAUTILUS_OK)return {};
        Dictionary action;
        action["stage"]=attack.stage;action["elapsed_s"]=attack.elapsed_s;action["duration_s"]=attack.duration_s;
        action["windup_s"]=attack.windup_s;action["active_s"]=attack.active_s;action["gear"]=attack.gear;
        const auto attack_info=gear(attack.gear);action["projectile"]=attack_info.get("projectile",false);action["blade"]=attack_info.get("blade",String());
        action["heavy"]=bool(attack.heavy);action["counter"]=bool(attack.counter);
        action["serial"]=int64_t(attack.serial);action["combo_step"]=attack.combo_step;action["buffered"]=bool(attack.buffered);
        action["cancel_actions"]=attack.cancel_actions;action["player_action"]=attack.player_action;
        action["dodge_buffered"]=bool(attack.dodge_buffered);
        action["counter_left_s"]=attack.counter_left_s;action["guard_age_s"]=attack.guard_age_s;
        action["attack_charge_phase"]=attack.attack_charge_phase;action["attack_prepare_fraction"]=attack.attack_prepare_fraction;
        action["jump_charge_phase"]=attack.jump_charge_phase;action["evade_direction"]=vec(attack.evade_direction);
        action["action_id"]=String::utf8(attack.action_id);action["animation"]=String::utf8(attack.animation);
        const auto debug_dict=[](const nautilus_combat_debug& info){
        Dictionary diagnostic;
        diagnostic["serial"]=int64_t(info.serial);diagnostic["target_id"]=int64_t(info.target_id);
        diagnostic["status"]=info.status;diagnostic["near_targets"]=info.near_targets;
        diagnostic["selection_occluded"]=info.selection_occluded;diagnostic["selection_angle"]=info.selection_angle;
        diagnostic["sweep_calls"]=info.sweep_calls;diagnostic["candidate_samples"]=info.candidate_samples;
        diagnostic["geometry_contacts"]=info.geometry_contacts;diagnostic["range_rejected"]=info.range_rejected;
        diagnostic["occluded_rejected"]=info.occluded_rejected;diagnostic["other_rejected"]=info.other_rejected;
        diagnostic["applied_hits"]=info.applied_hits;diagnostic["target_distance_m"]=info.target_distance_m;
        diagnostic["attack_range_m"]=info.attack_range_m;return diagnostic;
        };
        action["debug"]=debug_dict(attack.debug);action["last_debug"]=debug_dict(attack.last_debug);
        d["attack"]=action;
        uint32_t combat_count=0;
        if(nautilus_get_combat_actors(ctx,nullptr,0,&combat_count)!=NAUTILUS_OK)return {};
        combat_rows.resize(combat_count);
        if(combat_count&&nautilus_get_combat_actors(ctx,combat_rows.data(),combat_count,&combat_count)!=NAUTILUS_OK)return {};
        Dictionary combat_actors;
        for(const auto& x:combat_rows){
            Dictionary actor,attack,quick;Array equipped_visuals;
            actor["height"]=x.height_m;actor["stance"]=x.stance;actor["dodge_phase"]=x.dodge_phase;actor["moving"]=bool(x.moving);
            actor["bow_aim"]=bool(x.flags&NAUTILUS_INPUT_BOW_AIM);
            attack["stage"]=x.stage;attack["gear"]=x.gear;attack["elapsed_s"]=x.elapsed_s;attack["duration_s"]=x.duration_s;
            attack["windup_s"]=x.windup_s;attack["active_s"]=x.active_s;attack["attack_charge_phase"]=x.charge;
            attack["attack_prepare_fraction"]=x.prepare;attack["jump_charge_phase"]=x.jump;attack["evade_direction"]=vec(x.evade_direction);
            attack["animation"]=String::utf8(x.animation);attack["projectile"]=gear(x.gear).get("projectile",false);
            attack["blade"]=gear(x.gear).get("blade",String());attack["socket"]=gear(x.gear).get("attack_socket",0);attack["visual"]=gear(x.gear).get("visual",String());attack["serial"]=int64_t(x.serial);
            actor["action_direction"]=vec(x.action_direction);attack["pose_phase"]=x.pose_phase;actor["guard_phase"]=x.guard_phase;actor["guard_gear"]=x.guard_gear;
            actor["guard_animation"]=String::utf8(x.guard_animation);actor["aim_animation"]=String::utf8(x.aim_animation);
            actor["switch_animation"]=String::utf8(x.switch_animation);
            const auto binding=[&](uint32_t id,uint32_t kind){Dictionary b;b["gear"]=id;b["kind"]=kind;b["info"]=gear(id);return b;};
            const auto primary=binding(x.primary_gear,x.primary_binding),secondary=binding(x.secondary_gear,x.secondary_binding);
            actor["primary_binding"]=primary;actor["secondary_binding"]=secondary;
            if(!combat_rows.empty()&&x.id==combat_rows.front().id){
                d["guard_capable"]=x.guard_gear!=0;d["primary_binding"]=primary;d["secondary_binding"]=secondary;
                Dictionary player_bar=d["quickbar"];player_bar["primary_binding"]=primary;player_bar["secondary_binding"]=secondary;d["quickbar"]=player_bar;
            }
            actor["world_origin"]=vec(x.world_origin);
            quick["phase"]=x.switch_phase;quick["held_info"]=gear(x.gears[0]);
            Array held_weapons;
            for(uint32_t slot=0;slot<NAUTILUS_SLOT_COUNT;++slot){
                if(!x.gears[slot]||(slot==NAUTILUS_SLOT_OFF_HAND&&bool(gear(x.gears[0]).get("occupies_off_hand",false))))continue;
                const Dictionary item=gear(x.gears[slot]);
                equipped_visuals.append(item.get("visual",String()));
                if(!compact&&slot<=NAUTILUS_SLOT_OFF_HAND)held_weapons.append(item);
            }
            if(!compact)actor["held_weapons"]=held_weapons;
            actor["attack"]=attack;actor["quickbar"]=quick;actor["equipment_visuals"]=equipped_visuals;combat_actors[int64_t(x.id)]=actor;
        }
        d["combat_actors"]=combat_actors;
        uint32_t arrow_count=0;Array arrows;
        if(nautilus_get_arrows(ctx,nullptr,0,&arrow_count)!=NAUTILUS_OK)return {};
        if(arrow_count){
            arrow_rows.resize(arrow_count);
            if(nautilus_get_arrows(ctx,arrow_rows.data(),arrow_count,&arrow_count)!=NAUTILUS_OK)return {};
            for(const auto& row:arrow_rows){
                Dictionary flight;flight["id"]=int64_t(row.id);flight["p"]=vec(row.p);flight["direction"]=vec(row.direction);
                arrows.append(flight);
            }
        }
        d["arrows"]=arrows;
        d["equipment_mask"]=s.equipment_mask;d["swing"]=s.swing; d["swing_duration"]=s.swing_duration; d["dodge_phase"]=s.dodge_phase; d["stance"]=s.stance; d["message"]=s.message;
        d["planet_id"]=int64_t(u.current_planet_id); d["home_id"]=int64_t(u.home_planet_id);
        nautilus_weather_state climate{};
        nautilus_get_weather(ctx,u.current_planet_id,&climate);
        d["seasonal_moisture"]=climate.seasonal_moisture;
        d["style"]=p.style; d["planet_type_id"]=p.planet_type_id; d["weather"]=p.weather; d["day"]=h.day_fraction;
        d["seed"]=p.seed; d["berries"]=s.berries; d["friendship"]=int64_t(s.friendship);
        d["seeds"]=shop.seeds; d["equipped"]=bool(shop.tool_equipped);
        d["wood"]=h.wood; d["stone"]=h.stone;
        attr["health"]=a.health; attr["max_health"]=a.max_health; attr["stamina"]=a.stamina;
        attr["max_stamina"]=a.max_stamina; attr["attack"]=a.attack; attr["defense"]=a.defense;
        attr["speed"]=a.movement_speed_mps; d["attributes"]=attr;
        market["gold"]=int64_t(shop.gold); market["near"]=bool(shop.shop_near);
        market["buy"]=int64_t(shop.berry_buy_price); market["sell"]=int64_t(shop.berry_sell_price);
        market["seed"]=int64_t(shop.seed_price); market["tool"]=int64_t(shop.tool_price);
        d["shop"]=market;
        actor_rows.resize(s.actor_count);
        if(nautilus_get_actors(ctx,actor_rows.data(),s.actor_count))return {};
        // 正常刷新使用 SoA 传输，玩家保留字典；调试/重建继续使用完整旧快照。
        if(compact){
            PackedInt64Array ids;PackedVector3Array positions,forwards;
            PackedInt32Array kinds,modes;PackedByteArray attackable;PackedFloat32Array hp,max_hp;
            ids.resize(s.actor_count);positions.resize(s.actor_count);forwards.resize(s.actor_count);
            attackable.resize(s.actor_count);kinds.resize(s.actor_count);modes.resize(s.actor_count);hp.resize(s.actor_count);max_hp.resize(s.actor_count);
            auto* id=ids.ptrw();auto* pos=positions.ptrw();auto* f=forwards.ptrw();
            auto* targets=attackable.ptrw();auto* kind=kinds.ptrw();auto* mode=modes.ptrw();auto* health=hp.ptrw();auto* maximum=max_hp.ptrw();
            for(uint32_t i=0;i<s.actor_count;++i){
                const auto& x=actor_rows[i];id[i]=int64_t(x.id);pos[i]=vec(x.p);f[i]=vec(x.f);
                targets[i]=x.attackable;kind[i]=x.kind;mode[i]=x.mode;health[i]=x.hp;maximum[i]=x.max_health;
            }
            d["actor_ids"]=ids;d["actor_positions"]=positions;d["actor_forwards"]=forwards;
            d["actor_attackable"]=attackable;d["actor_kinds"]=kinds;d["actor_modes"]=modes;d["actor_hp"]=hp;d["actor_max_hp"]=max_hp;
        }
        for(size_t i=0;i<(compact?std::min<size_t>(1,actor_rows.size()):actor_rows.size());++i){
            const auto& x=actor_rows[i];Dictionary row;
            row["id"]=int64_t(x.id);row["p"]=vec(x.p);row["f"]=vec(x.f);
            row["attackable"]=bool(x.attackable);row["kind"]=x.kind;row["mode"]=x.mode;row["hp"]=x.hp;row["max_hp"]=x.max_health;actors.append(row);
        }
        bush_rows.resize(s.bush_count);resource_rows.resize(p.resource_count);building_rows.resize(h.building_count);
        if(nautilus_get_bushes(ctx,bush_rows.data(),s.bush_count)||
           nautilus_get_resources(ctx,resource_rows.data(),p.resource_count)||
           nautilus_get_buildings(ctx,building_rows.data(),h.building_count))return {};
        const auto make_bushes=[&]{
            Array result;for(const auto& x:bush_rows){Dictionary row;row["id"]=int64_t(x.id);row["p"]=vec(x.p);row["ready"]=compact?double(x.ready>0):x.ready;result.append(row);}return result;
        };
        const auto make_resources=[&]{
            Array result;for(const auto& x:resource_rows){Dictionary row;row["id"]=int64_t(x.id);row["p"]=vec(x.p);row["ready"]=compact?double(x.ready>0):x.ready;row["kind"]=x.kind;result.append(row);}return result;
        };
        const auto make_buildings=[&]{
            Array result;for(const auto& x:building_rows){Dictionary row;row["p"]=vec(x.p);row["f"]=vec(x.f);row["id"]=int64_t(x.id);row["kind"]=x.kind;result.append(row);}return result;
        };
        if(compact){
            // 资源倒计时的精确值由 snapshot() 提供；表现只关心成熟边界。
            // 不能使用 memcmp：C 结构体可能包含填充字节。
            if(last_bushes.size()!=bush_rows.size()||!std::equal(last_bushes.begin(),last_bushes.end(),bush_rows.begin(),[](const auto& a,const auto& b){return a.id==b.id&&same(a.p,b.p)&&(a.ready>0)==(b.ready>0);})){
                visual_bushes=make_bushes();last_bushes=bush_rows;
            }
            if(last_resources.size()!=resource_rows.size()||!std::equal(last_resources.begin(),last_resources.end(),resource_rows.begin(),[](const auto& a,const auto& b){return a.id==b.id&&same(a.p,b.p)&&a.kind==b.kind&&(a.ready>0)==(b.ready>0);})){
                visual_resources=make_resources();last_resources=resource_rows;
            }
            if(last_buildings.size()!=building_rows.size()||!std::equal(last_buildings.begin(),last_buildings.end(),building_rows.begin(),[](const auto& a,const auto& b){return a.id==b.id&&a.kind==b.kind&&same(a.p,b.p)&&same(a.f,b.f);})){
                visual_buildings=make_buildings();last_buildings=building_rows;
            }
            bushes=visual_bushes;resources=visual_resources;buildings=visual_buildings;
        }else{bushes=make_bushes();resources=make_resources();buildings=make_buildings();}
        if(!compact){
            hurt_rows.resize(s.actor_count);
            if(nautilus_get_hurt_bodies(ctx,hurt_rows.data(),s.actor_count)!=NAUTILUS_OK)return {};
            Dictionary shapes;for(const auto& row:hurt_rows){
                Dictionary shape;shape["a"]=vec(row.a);shape["b"]=vec(row.b);shape["r"]=row.radius;
                shape["alert_range_m"]=row.alert_range_m;
                shape["view_angle_deg"]=row.view_angle_deg;
                shape["target_id"]=int64_t(row.target_id);
                shape["last_enemy"]=int64_t(row.last_enemy);
                shape["ai_state"]=String::utf8(row.ai_state);
                shape["disengage_reason"]=String::utf8(row.disengage_reason);
                shapes[int64_t(row.id)]=shape;
            }
            d["hurt_bodies"]=shapes;
        }
        d["actors"]=actors; d["bushes"]=bushes; d["resources"]=resources; d["buildings"]=buildings;
        return d;
    }
    Dictionary terrain() const {
        nautilus_planet_state p{};
        if(nautilus_get_planet(ctx,&p)) return {};
        std::vector<nautilus_terrain_sample> rows(p.width*p.height);
        if(nautilus_get_terrain(ctx,rows.data(),uint32_t(rows.size()))) return {};
        PackedFloat32Array heights; PackedInt32Array surfaces;
        heights.resize(rows.size()); surfaces.resize(rows.size());
        for(size_t i=0;i<rows.size();++i) { heights.set(i,rows[i].height_m); surfaces.set(i,rows[i].surface); }
        PackedVector3Array directions;
        directions.resize(rows.size());
        for(unsigned y=0;y<p.height;++y)for(unsigned x=0;x<p.width;++x)
            directions.set(y*p.width+x,vec(nautilus::terrain_direction(x,y)));
        PackedInt32Array indices;
        nautilus::terrain_triangles([&](unsigned a,unsigned b,unsigned c){
            indices.append(a);indices.append(c);indices.append(b); // Godot 正面为顺时针
        });
        Array floor;
        for(auto block:nautilus::home_floor)floor.append(Array::make(vec(block.center),vec(block.size)));
        Dictionary d; d["width"]=p.width; d["height"]=p.height; d["heights"]=heights; d["surfaces"]=surfaces;
        d["directions"]=directions;d["indices"]=indices;d["home_floor"]=floor;d["home_distance_m"]=nautilus::home_distance_m;
        return d;
    }
    Array scenery() const {
        uint32_t n=0; Array out;
        if(nautilus_get_scenery(ctx,nullptr,0,&n)) return out;
        std::vector<nautilus_scenery> rows(n);
        if(nautilus_get_scenery(ctx,rows.data(),n,&n)) return out;
        for(const auto& x:rows) { Dictionary row; row["p"]=vec(x.p); row["radius"]=x.radius_m; row["kind"]=x.kind; out.append(row); }
        return out;
    }
    bool construction_tool_equipped() const {return nautilus_is_construction_tool_equipped(ctx)!=0;}
    Array build_options()const{
        Array out;uint32_t count=0;if(nautilus_get_build_kinds(ctx,nullptr,0,&count)!=NAUTILUS_OK)return out;
        std::vector<uint32_t> kinds(count);if(nautilus_get_build_kinds(ctx,kinds.data(),count,&count)!=NAUTILUS_OK)return out;
        for(auto kind:kinds)out.append(build_option(kind));return out;
    }
    Dictionary build_option(uint32_t kind) const {
        nautilus_build_option value{};
        Dictionary row;
        if(nautilus_get_build_option(ctx,kind,&value)!=NAUTILUS_OK)return row;
        row["kind"]=value.kind;
        row["name"]=String::utf8(value.name);
        row["wood"]=value.wood;
        row["stone"]=value.stone;
        row["owned"]=value.owned;
        return row;
    }
    Dictionary building_preview(uint32_t kind,double rotation) const {
        nautilus_building building{};uint32_t allowed=0;
        Dictionary row;
        if(nautilus_preview_building(ctx,kind,rotation,&building,&allowed)!=NAUTILUS_OK)return row;
        row["p"]=vec(building.p);
        row["f"]=vec(building.f);
        row["allowed"]=allowed!=0;
        return row;
    }
    int craft_building(uint32_t kind){return nautilus_craft_building(ctx,kind);}
    int place_building(uint32_t kind,double rotation,uint32_t scope){return nautilus_place_building(ctx,kind,rotation,scope);}
    int remove_building(int64_t id){return nautilus_remove_building(ctx,id);}
    int facility_action(int64_t id,uint32_t operation,int64_t item,uint32_t quantity){
        return nautilus_facility_action(ctx,id,operation,item,quantity);
    }
    Dictionary home_process(uint32_t kind) const {
        nautilus_home_process value{};
        Dictionary row;
        if(nautilus_get_home_process(ctx,kind,&value)!=NAUTILUS_OK)return row;
        row["duration_s"]=value.duration_s;
        row["heal_hp"]=value.heal_hp;
        row["input_name"]=String::utf8(value.input_name);
        row["output_name"]=String::utf8(value.output_name);
        row["input_count"]=value.input_count;
        row["output_count"]=value.output_count;
        return row;
    }
    int upgrade_building(int64_t id,int64_t revision){return nautilus_upgrade_building(ctx,id,revision);}
    Dictionary building_access(int64_t id)const{
        nautilus_asset_access a{};Dictionary row;
        if(nautilus_get_building_access(ctx,id,&a)!=NAUTILUS_OK)return row;
        row["owner"]=int64_t(a.owner);row["organization"]=int64_t(a.organization);row["revision"]=int64_t(a.revision);row["scope"]=a.scope;row["permissions"]=a.permissions;row["level"]=a.level;row["max_level"]=a.max_level;
        return row;
    }
    int set_building_access(int64_t id,uint32_t scope,int64_t revision){return nautilus_set_building_access(ctx,id,scope,revision);}
    int grant_building_access(int64_t id,int64_t member,uint32_t rights,int64_t revision){return nautilus_grant_building_access(ctx,id,member,rights,revision);}
    Dictionary facility(int64_t id) const {
        nautilus_facility_state state{};
        Dictionary row;
        if(nautilus_get_facility(ctx,id,&state)!=NAUTILUS_OK)return row;
        row["kind"]=state.kind;row["capability"]=state.capability;
        row["phase"]=state.phase;
        row["remaining_ms"]=int64_t(state.remaining_ms);
        row["capacity"]=state.capacity;row["job_id"]=int64_t(state.job_id);row["initiator"]=int64_t(state.initiator);
        row["claimable"]=state.claimable!=0;row["cancellable"]=state.cancellable!=0;row["output_count"]=state.output_count;row["job_count"]=state.job_count;row["job_capacity"]=state.job_capacity;
        if(state.capability==NAUTILUS_FACILITY_PRODUCTION){
            std::vector<nautilus_production_job> jobs(state.job_count);uint32_t count=0;Array rows;
            if(nautilus_get_production_jobs(ctx,id,jobs.data(),state.job_count,&count)==NAUTILUS_OK)for(uint32_t i=0;i<count;++i){
                const auto& job=jobs[i];Dictionary entry;entry["id"]=int64_t(job.job_id);entry["phase"]=job.phase;entry["claimable"]=bool(job.claimable);entry["cancellable"]=bool(job.cancellable);entry["output_count"]=job.output_count;rows.append(entry);
            }
            row["jobs"]=rows;
        }
        if(state.capability==NAUTILUS_FACILITY_STORAGE){
            std::vector<nautilus_player_item> stored(state.item_count);
            uint32_t count=0;
            if(nautilus_get_warehouse_items(ctx,id,stored.data(),state.item_count,&count)!=NAUTILUS_OK)return {};
            Array items;
            for(uint32_t i=0;i<count;++i){
                Dictionary item;
                item["id"]=int64_t(stored[i].id);
                item["name"]=String::utf8(stored[i].name);
                item["quantity"]=stored[i].quantity;
                items.append(item);
            }
            row["items"]=items;
        }
        return row;
    }
    Dictionary inventory() const {
        nautilus_player_inventory_state s{};
        if(nautilus_get_player_inventory(ctx,&s,nullptr,0)) return {};
        std::vector<nautilus_player_item> rows(s.item_count);
        if(nautilus_get_player_inventory(ctx,&s,rows.data(),s.item_count)) return {};
        Dictionary d; Array items,names;
        d["gold"]=int64_t(s.gold); d["used"]=s.bag_used; d["slots"]=s.bag_slots; d["bag_count"]=s.bag_count;
        std::vector<nautilus_bag_name> bag_names(s.bag_count);
        if(nautilus_get_bag_names(ctx,bag_names.data(),s.bag_count))return {};
        for(const auto& name:bag_names)names.append(String::utf8(name.text));
        d["bag_names"]=names;
        d["weight"]=int64_t(s.bag_weight_g); d["max_weight"]=int64_t(s.bag_max_weight_g);
        for(const auto& x:rows) { Dictionary row; row["id"]=int64_t(x.id); row["name"]=String::utf8(x.name);
            row["quantity"]=x.quantity; row["slot"]=x.slot; row["target_slot"]=x.target_slot; row["bag_index"]=x.bag_index; row["slot_index"]=int64_t(x.slot_index); row["category"]=String::utf8(x.category);
            row["definition"]=String::utf8(x.definition_id);load_gears();
            const Dictionary info=gear_by_definition.get(row["definition"],Dictionary{});row["icon"]=info.get("icon",String());items.append(row); }
        d["items"]=items; return d;
    }
    Array planets() const {
        nautilus_universe_state s{}; Array out;
        if(nautilus_get_universe(ctx,&s)) return out;
        std::vector<nautilus_planet_record> rows(s.planet_count);
        if(nautilus_get_planets(ctx,rows.data(),s.planet_count)) return out;
        for(const auto& x:rows) { Dictionary d; d["id"]=int64_t(x.planet_id); d["style"]=x.style; d["planet_type_id"]=x.planet_type_id;
            d["status"]=x.status; d["seed"]=x.seed;
            d["position"]=Vector3(x.x,x.y,x.z);
            nautilus_weather_state weather{};
            if(nautilus_get_weather(ctx,x.planet_id,&weather)==NAUTILUS_OK){
                d["weather"]=weather.type; d["temperature"]=weather.temperature_c;
            }
            out.append(d); }
        return out;
    }
    int travel(int64_t id,int action) { return nautilus_travel(ctx,id,action); }
    PackedByteArray save_data() const {
        uint32_t n=0; PackedByteArray data;
        const char* bytes=nullptr;
        if(nautilus_capture_save(ctx,&bytes,&n) || data.resize(n)!=0) return {};
        std::memcpy(data.ptrw(),bytes,n);
        return data;
    }
    int restore_data(const PackedByteArray& data) {
        gear_loaded=false;
        if(data.is_empty() || data.size()>8*1024*1024) return NAUTILUS_INVALID_ARGUMENT;
        return nautilus_restore_universe(ctx,reinterpret_cast<const char*>(data.ptr()),uint32_t(data.size()));
    }
};

void initialize(ModuleInitializationLevel level) {
    if(level==MODULE_INITIALIZATION_LEVEL_SCENE){ ClassDB::register_class<NautilusBridge>(); ClassDB::register_class<NautilusWire>(); }
}
void uninitialize(ModuleInitializationLevel) {}
extern "C" GDExtensionBool GDE_EXPORT nautilus_library_init(
    GDExtensionInterfaceGetProcAddress get_proc_address,
    GDExtensionClassLibraryPtr library, GDExtensionInitialization* initialization) {
    GDExtensionBinding::InitObject init(get_proc_address,library,initialization);
    init.register_initializer(initialize); init.register_terminator(uninitialize);
    init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return init.init();
}
