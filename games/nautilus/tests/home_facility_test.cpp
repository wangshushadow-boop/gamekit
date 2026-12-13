#include "building_ids.hpp"
#include "nautilus/nautilus_api.h"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " << #expr << '\n'; std::exit(1); } } while (false)

namespace {
constexpr uint64_t home_planet = 22;

YAML::Node saved(nautilus_context* ctx) {
    uint32_t size = 0;
    const char* bytes = nullptr;
    CHECK(nautilus_capture_save(ctx, &bytes, &size) == NAUTILUS_OK);
    return YAML::Load(std::string(bytes, size));
}

nautilus_error restore(nautilus_context* ctx, const YAML::Node& data) {
    const auto bytes = YAML::Dump(data);
    return nautilus_restore_universe(ctx, bytes.data(), static_cast<uint32_t>(bytes.size()));
}

YAML::Node home_progress(const YAML::Node& data) {
    for(const auto& mount:data["relationships"]["instance_mounts"])
        if(mount["planet_id"].as<uint64_t>()==home_planet)
            for(const auto& row:data["instances"])
                if(row["instance_id"].as<uint64_t>()==mount["instance_id"].as<uint64_t>())return row["data"]["progress"];
    std::abort();
}

YAML::Node facility_record(const YAML::Node& data, uint64_t building_id) {
    for (const auto& row : home_progress(data)["facilities"])
        if (row["building_id"].as<uint64_t>() == building_id) return row;
    std::abort();
}

nautilus_facility_state state(nautilus_context* ctx, uint64_t id) {
    nautilus_facility_state out{};
    CHECK(nautilus_get_facility(ctx, id, &out) == NAUTILUS_OK);
    CHECK(out.building_id == id);
    return out;
}

std::vector<nautilus_player_item> bag(nautilus_context* ctx) {
    nautilus_player_inventory_state out{};
    CHECK(nautilus_get_player_inventory(ctx, &out, nullptr, 0) == NAUTILUS_OK);
    std::vector<nautilus_player_item> rows(out.item_count);
    CHECK(nautilus_get_player_inventory(ctx, &out, rows.data(), out.item_count) == NAUTILUS_OK);
    return rows;
}

std::vector<nautilus_player_item> stock(nautilus_context* ctx, uint64_t id) {
    uint32_t count = 0;
    CHECK(nautilus_get_warehouse_items(ctx, id, nullptr, 0, &count) == NAUTILUS_OK);
    std::vector<nautilus_player_item> rows(count);
    CHECK(nautilus_get_warehouse_items(ctx, id, rows.data(), count, &count) == NAUTILUS_OK);
    return rows;
}

nautilus_player_item stack(nautilus_context* ctx, std::string_view definition) {
    for (const auto& item : bag(ctx))
        if (item.slot == NAUTILUS_BAG_ITEM && item.definition_id == definition) return item;
    return {};
}

uint64_t build(nautilus_context* ctx, uint32_t kind) {
    nautilus_build_option before{}, after{};
    CHECK(nautilus_get_build_option(ctx, kind, &before) == NAUTILUS_OK);
    CHECK(nautilus_craft_building(ctx, kind) == NAUTILUS_OK);
    CHECK(nautilus_get_build_option(ctx, kind, &after) == NAUTILUS_OK && after.owned == before.owned + 1);
    // 沿球面转身寻找合法位置。实际放置、碰撞和朝向均从公开客户端接口读取。
    constexpr double rotation = std::numbers::pi / 3;
    for (unsigned i = 0; i < 72; ++i) {
        const double angle = i * std::numbers::pi / 36;
        const nautilus_vec3 direction{std::sin(angle), 0, std::cos(angle)};
        uint32_t steps = 0, allowed = 0;
        CHECK(nautilus_submit_motion(ctx, {}, direction, 0, 0, 0) == NAUTILUS_OK);
        CHECK(nautilus_update(ctx, 20, &steps) == NAUTILUS_OK && steps == 1);
        nautilus_building preview{};
        CHECK(nautilus_preview_building(ctx, kind, rotation, &preview, &allowed) == NAUTILUS_OK);
        if (!allowed) continue;
        CHECK(nautilus_place_building(ctx, kind, rotation, NAUTILUS_ASSET_PUBLIC) == NAUTILUS_OK);
        nautilus_home_state home{};
        CHECK(nautilus_get_home(ctx, &home) == NAUTILUS_OK && home.building_count == 1);
        nautilus_building building{};
        CHECK(nautilus_get_buildings(ctx, &building, 1) == NAUTILUS_OK && building.kind == kind);
        CHECK(building.p.x == preview.p.x && building.p.y == preview.p.y && building.p.z == preview.p.z);
        CHECK(building.f.x == preview.f.x && building.f.y == preview.f.y && building.f.z == preview.f.z);
        return building.id;
    }
    std::cerr << "找不到设施放置位置 " << kind << '\n';
    std::abort();
}

uint64_t public_planet(nautilus_context* ctx) {
    nautilus_universe_state universe{};
    CHECK(nautilus_get_universe(ctx, &universe) == NAUTILUS_OK);
    std::vector<nautilus_planet_record> planets(universe.planet_count);
    CHECK(nautilus_get_planets(ctx, planets.data(), universe.planet_count) == NAUTILUS_OK);
    for (const auto& row : planets) if (row.status == NAUTILUS_PUBLIC) return row.planet_id;
    std::abort();
}

void warehouse(nautilus_context* ctx) {
    const auto id = build(ctx, test_buildings::warehouse);
    const auto berries = stack(ctx, "nautilus_berry");
    CHECK(berries.quantity >= 3 && state(ctx, id).capacity > 0);
    CHECK(nautilus_facility_action(ctx, id, NAUTILUS_DEPOSIT, berries.id, 3) == NAUTILUS_OK);
    CHECK(stack(ctx, "nautilus_berry").quantity == berries.quantity - 3);
    CHECK(stock(ctx, id).size() == 1 && stock(ctx, id)[0].quantity == 3);
    CHECK(nautilus_remove_building(ctx, id) != NAUTILUS_OK);
    auto full = saved(ctx);
    const auto record = facility_record(full, id);
    // 装满每个格子，改用另一种物品转入；失败后玩家与仓库均应保持原有数量。
    auto items = record["items"];
    const auto capacity = state(ctx, id).capacity;
    auto next_item=full["next_item_id"].as<uint64_t>();
    for (uint32_t cell = 1; cell < capacity; ++cell) {
        auto item = YAML::Clone(items[0]);
        item["item_id"] = next_item++;
        item["slot_index"] = cell;
        item["quantity"] = 1;
        items.push_back(item);
    }
    full["next_item_id"]=next_item;
    const auto original = saved(ctx);
    CHECK(restore(ctx, full) == NAUTILUS_OK);
    const auto wood = stack(ctx, "nautilus_wood");
    CHECK(nautilus_facility_action(ctx, id, NAUTILUS_DEPOSIT, wood.id, 1) == NAUTILUS_NO_SPACE);
    CHECK(stack(ctx, "nautilus_wood").quantity == wood.quantity && stock(ctx, id).size() == capacity);
    CHECK(restore(ctx, original) == NAUTILUS_OK);

    const auto away = public_planet(ctx);
    CHECK(nautilus_travel(ctx, away, NAUTILUS_VISIT) == NAUTILUS_OK);
    nautilus_home_state other{};
    CHECK(nautilus_get_home(ctx, &other) == NAUTILUS_OK && other.building_count == 0);
    CHECK(restore(ctx, saved(ctx)) == NAUTILUS_OK);
    uint32_t steps = 0;
    nautilus_snapshot snapshot{};
    CHECK(nautilus_submit_input(ctx, 0, 0, 0, NAUTILUS_PLANT) == NAUTILUS_OK);
    CHECK(nautilus_update(ctx, 20, &steps) == NAUTILUS_OK && steps == 1);
    CHECK(nautilus_get_snapshot(ctx, &snapshot) == NAUTILUS_OK && snapshot.message != NAUTILUS_OWNERSHIP_REQUIRED);
    nautilus_home_state after{};
    CHECK(nautilus_get_home(ctx, &after) == NAUTILUS_OK && after.wood == other.wood && after.stone == other.stone);
    CHECK(nautilus_facility_action(ctx, 0, NAUTILUS_USE_PILL, 0, 0) != NAUTILUS_DENIED);
    CHECK(nautilus_facility_action(ctx, id, NAUTILUS_WITHDRAW, 1, 1) == NAUTILUS_OUT_OF_REACH);
    // 即使坏记录属于休眠星球，整份读档也必须失败且保留当前会话。
    auto broken = saved(ctx);
    facility_record(broken, id)["items"][0]["definition_id"] = "unknown_item";
    CHECK(restore(ctx, broken) == NAUTILUS_INVALID_SAVE);
    nautilus_universe_state active{};
    CHECK(nautilus_get_universe(ctx, &active) == NAUTILUS_OK && active.current_planet_id == away);
    CHECK(nautilus_travel(ctx, home_planet, NAUTILUS_VISIT) == NAUTILUS_OK);
    const auto restored = stock(ctx, id);
    CHECK(restored.size() == 1 && restored[0].quantity == 3);
    CHECK(nautilus_facility_action(ctx, id, NAUTILUS_WITHDRAW, restored[0].id, 3) == NAUTILUS_OK);
    CHECK(stack(ctx, "nautilus_berry").quantity == berries.quantity && stock(ctx, id).empty());
    CHECK(nautilus_remove_building(ctx, id) == NAUTILUS_OK);
}

// 模拟关掉客户端后经过足够长时间，避免真实等待作物或丹炉计时。
void finish_offline(nautilus_context* ctx, uint64_t id) {
    auto data = saved(ctx);
    auto task = facility_record(data, id)["jobs"][0];
    CHECK(task["duration_ms"].as<uint64_t>() > 1);
    task["started_at_ms"] = 1;
    CHECK(restore(ctx, data) == NAUTILUS_OK);
    CHECK(state(ctx, id).phase == 2 && state(ctx, id).remaining_ms == 0);
}

// 用真实背包的格数构造满包存档；物资留在丹炉中，腾出空间后仍然可领。
void check_full_bag_claim(nautilus_context* ctx, uint64_t furnace) {
    const auto ready = saved(ctx);
    auto full = YAML::Clone(ready);
    auto stacks = full["characters"][0]["stacks"];
    std::set<std::pair<uint32_t,uint32_t>> occupied;
    for (const auto& row : stacks)
        occupied.emplace(row["bag_index"].as<uint32_t>(), row["slot_index"].as<uint32_t>());
    nautilus_player_inventory_state inventory{};
    CHECK(nautilus_get_player_inventory(ctx, &inventory, nullptr, 0) == NAUTILUS_OK);
    uint64_t fixture_id = full["next_item_id"].as<uint64_t>();
    for (uint32_t bag_index = 0; bag_index < inventory.bag_count; ++bag_index) {
        for (uint32_t cell = 0; cell < inventory.bag_slots; ++cell) {
            if (occupied.contains({bag_index,cell})) continue;
            YAML::Node row;
            row["bag_index"] = bag_index;
            row["slot_index"] = cell;
            row["item_id"] = ++fixture_id;
            row["definition_id"] = "nautilus_berry";
            row["quantity"] = 1;
            stacks.push_back(row);
        }
    }
    full["next_item_id"]=fixture_id+1;
    CHECK(restore(ctx, full) == NAUTILUS_OK);
    CHECK(nautilus_facility_action(ctx, furnace, NAUTILUS_CLAIM_JOB, state(ctx, furnace).job_id, 0) == NAUTILUS_NO_SPACE);
    CHECK(state(ctx, furnace).phase == 2 && !stack(ctx, "nautilus_healing_pill").id);
    CHECK(restore(ctx, ready) == NAUTILUS_OK);
}

void tune_production(nautilus_context* ctx,uint64_t plot,const std::filesystem::path& root) {
    namespace fs=std::filesystem;
    constexpr auto path="config/industry.yaml";
    const auto staging=fs::temp_directory_path()/("nautilus-production-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directories(staging/"config"));
    auto rules=YAML::LoadFile((root/path).string());
    auto update=[&](double speed,bool validate_only=false){
        rules["production"]["speed"]=speed;
        CHECK(std::ofstream(staging/path)<<rules);
        return nautilus_apply_rules(ctx,staging.string().c_str(),path,validate_only);
    };
    auto jobs=[&]{
        std::vector<nautilus_production_job> rows(3);
        uint32_t count=0;
        CHECK(nautilus_get_production_jobs(ctx,plot,rows.data(),3,&count)==NAUTILUS_OK);
        rows.resize(count);
        return rows;
    };
    CHECK(nautilus_facility_action(ctx,plot,NAUTILUS_START_JOB,0,0)==NAUTILUS_OK);
    const auto before=jobs();
    CHECK(before.size()==2);
    CHECK(update(2,true)==NAUTILUS_OK);
    CHECK(update(0)!=NAUTILUS_OK);
    CHECK(nautilus_apply_section(ctx,"definitions.buildings[1].radius_m","0.75",0)==NAUTILUS_CONFIG_ERROR);
    CHECK(nautilus_apply_section(ctx,"definitions.buildings[4].production.recipe","missing",0)==NAUTILUS_CONFIG_ERROR);
    CHECK(nautilus_apply_section(ctx,"definitions.buildings[4].production.queue_capacity","8",0)==NAUTILUS_CONFIG_ERROR);
    CHECK(nautilus_apply_section(ctx,"definitions.recipes[farm_crop].duration_ms","0",0)==NAUTILUS_CONFIG_ERROR);
    CHECK(nautilus_apply_section(ctx,"definitions.recipes[farm_crop].inputs[0].item","nautilus_unknown",0)==NAUTILUS_CONFIG_ERROR);
    CHECK(jobs().back().ready_at_ms==before.back().ready_at_ms);
    CHECK(update(2)==NAUTILUS_OK);
    // 修改配方只作用于新任务，已排队的任务继续使用原计划。
    CHECK(nautilus_apply_section(ctx,"definitions.recipes[farm_crop].duration_ms","24000",0)==NAUTILUS_OK);
    CHECK(nautilus_facility_action(ctx,plot,NAUTILUS_START_JOB,0,0)==NAUTILUS_OK);
    const auto after=jobs();
    CHECK(after.size()==3&&after[0].ready_at_ms<before[0].ready_at_ms);
    for(size_t i=1;i<after.size();++i){
        CHECK(after[i].started_at_ms==after[i-1].ready_at_ms);
        CHECK(after[i].ready_at_ms-after[i].started_at_ms==(i==1?15000:12000));
    }
    CHECK(update(1)==NAUTILUS_OK);
    CHECK(nautilus_apply_section(ctx,"definitions.recipes[farm_crop].duration_ms","30000",0)==NAUTILUS_OK);
    CHECK(jobs().back().ready_at_ms>after.back().ready_at_ms);
    for(size_t i=2;i>0;--i)
        CHECK(nautilus_facility_action(ctx,plot,NAUTILUS_CANCEL_JOB,after[i].job_id,0)==NAUTILUS_OK);
    fs::remove(staging/path);
    fs::remove(staging/"config");
    fs::remove(staging);
}

void shared_recipes(const std::filesystem::path& root){
    namespace fs=std::filesystem;
    const auto fixture=fs::temp_directory_path()/("nautilus-buildings-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(fixture));
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    const auto path=fixture/"config/definitions/buildings/buildings.yaml";
    auto source=YAML::LoadFile(path.string());
    auto rows=source["definitions"];
    // 自定义家园无需长椅、小屋，两个设施可以共用套件和生产配方。
    YAML::Node custom(YAML::NodeType::Sequence);
    for(auto row:rows)if(row["abstract"].as<bool>(false)||row["id"].as<uint32_t>()==test_buildings::farmland)
        custom.push_back(row);
    custom.push_back(YAML::Load("{id: 407, extends: 4, name: 新灵田}"));
    source["definitions"]=custom;
    CHECK(std::ofstream(path)<<source);
    nautilus_context* raw=nullptr;
    CHECK(nautilus_create_universe(fixture.string().c_str(),42,11,home_planet,1,1,&raw)==NAUTILUS_OK);
    std::unique_ptr<nautilus_context,decltype(&nautilus_destroy)> ctx(raw,nautilus_destroy);
    uint32_t kinds[2]{},written=0;
    CHECK(nautilus_get_build_kinds(raw,kinds,2,&written)==NAUTILUS_OK&&written==2&&kinds[0]==4&&kinds[1]==407);
    CHECK(nautilus_apply_section(raw,"definitions.recipes[farm_crop].outputs[0].quantity","5",0)==NAUTILUS_OK);
    for(auto kind:kinds){
        nautilus_home_process process{};
        CHECK(nautilus_get_home_process(raw,kind,&process)==NAUTILUS_OK&&process.output_count==5);
    }
    const auto id=build(raw,407);
    CHECK(nautilus_facility_action(raw,id,NAUTILUS_START_JOB,0,0)==NAUTILUS_OK);
    CHECK(state(raw,id).output_count==5);
    ctx.reset();
    fs::remove_all(fixture);
}

void production(nautilus_context* ctx,const std::filesystem::path& root) {
    const auto plot = build(ctx, test_buildings::farmland);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_START_JOB, 0, 0) == NAUTILUS_OK);
    CHECK(state(ctx, plot).phase == 1 && state(ctx, plot).remaining_ms > 0);
    tune_production(ctx,plot,root);
    const auto cancelled = state(ctx, plot).job_id;
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_CANCEL_JOB, cancelled, 0) == NAUTILUS_OK);
    CHECK(!state(ctx, plot).job_count);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_CANCEL_JOB, cancelled, 0) != NAUTILUS_OK);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_START_JOB, 0, 0) == NAUTILUS_OK);
    const auto crop = state(ctx, plot).job_id;
    CHECK(crop > cancelled);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_CANCEL_JOB, cancelled, 0) == NAUTILUS_STALE_REVISION);
    CHECK(state(ctx, plot).job_id == crop);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_CLAIM_JOB, state(ctx, plot).job_id, 0) == NAUTILUS_NOT_READY);
    CHECK(nautilus_remove_building(ctx, plot) != NAUTILUS_OK);
    finish_offline(ctx, plot);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_CLAIM_JOB, state(ctx, plot).job_id, 0) == NAUTILUS_OK);
    CHECK(state(ctx, plot).phase == 0);
    CHECK(nautilus_facility_action(ctx, plot, NAUTILUS_CLAIM_JOB, crop, 0) != NAUTILUS_OK);
    CHECK(nautilus_remove_building(ctx, plot) == NAUTILUS_OK);

    const auto furnace = build(ctx, test_buildings::furnace);
    CHECK(nautilus_facility_action(ctx, furnace, NAUTILUS_START_JOB, 0, 0) == NAUTILUS_OK);
    CHECK(state(ctx, furnace).phase == 1);
    CHECK(nautilus_facility_action(ctx, furnace, NAUTILUS_CLAIM_JOB, state(ctx, furnace).job_id, 0) == NAUTILUS_NOT_READY);
    finish_offline(ctx, furnace);
    check_full_bag_claim(ctx, furnace);
    const auto pill = state(ctx, furnace).job_id;
    CHECK(nautilus_facility_action(ctx, furnace, NAUTILUS_CLAIM_JOB, pill, 0) == NAUTILUS_OK);
    CHECK(nautilus_facility_action(ctx, furnace, NAUTILUS_CLAIM_JOB, pill, 0) != NAUTILUS_OK);
    nautilus_player_attributes a{};
    CHECK(nautilus_get_player_attributes(ctx, &a) == NAUTILUS_OK);
    auto player_state = saved(ctx);
    player_state["characters"][0]["hp"] = a.max_health;
    CHECK(restore(ctx, player_state) == NAUTILUS_OK);
    CHECK(nautilus_facility_action(ctx, 0, NAUTILUS_USE_PILL, 0, 0) == NAUTILUS_FULL_HEALTH);
    CHECK(stack(ctx, "nautilus_healing_pill").quantity == 1);
    player_state["characters"][0]["hp"] = 1;
    CHECK(restore(ctx, player_state) == NAUTILUS_OK);
    CHECK(nautilus_facility_action(ctx, 0, NAUTILUS_USE_PILL, 0, 0) == NAUTILUS_OK);
    CHECK(nautilus_get_player_attributes(ctx, &a) == NAUTILUS_OK && a.health > 1 && a.health <= a.max_health);
    CHECK(nautilus_facility_action(ctx, 0, NAUTILUS_USE_PILL, 0, 0) != NAUTILUS_OK);
}
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    shared_recipes(argv[1]);
    nautilus_context* raw = nullptr;
    CHECK(nautilus_create_universe(argv[1], 42, 11, home_planet, 1, 1, &raw) == NAUTILUS_OK);
    std::unique_ptr<nautilus_context, decltype(&nautilus_destroy)> ctx(raw, nautilus_destroy);
    warehouse(ctx.get());
    production(ctx.get(),argv[1]);
}
