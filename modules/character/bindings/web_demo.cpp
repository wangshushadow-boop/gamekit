#include "gamekit/character/character_manager.hpp"
#include "gamekit/character/template_loader.hpp"
#include <cmath>
#include <memory>
#include <vector>

using namespace gamekit::character;
namespace {
constexpr int max_count = 10000;
constexpr int stride = 11;
std::unique_ptr<CharacterManager> manager;
std::vector<CharacterId> ids;
std::vector<float> buffer;
}

// 仅用于演示：重建会话后 ID 从 1 开始，最多 10000，float 可精确表示。
extern "C" {
int demo_reset(int count) {
    if (count < 1 || count > max_count) return -1;
    try {
        auto next = std::make_unique<CharacterManager>();
        for (const auto* path : {"/templates/example.yaml", "/templates/archer.yaml"}) {
            auto definition = load_template(path);
            if (!definition || next->register_template(std::move(definition.value)) != CharacterError::none)
                return -2;
        }
        auto infantry = next->create_batch("infantry_basic", (count + 1) / 2);
        auto archer = next->create_batch("archer_basic", count / 2);
        if (!infantry || !archer) return -3;
        auto next_ids = std::move(infantry.value);
        next_ids.insert(next_ids.end(), archer.value.begin(), archer.value.end());
        const int columns = static_cast<int>(std::ceil(std::sqrt(count)));
        const float offset = (columns - 1) * 0.75f;
        for (int i = 0; i < count; ++i) {
            Transform t{(i % columns) * 1.5f - offset, 0, (i / columns) * 1.5f - offset, 0};
            if (next->set_transform(next_ids[i], t) != CharacterError::none) return -3;
        }
        manager = std::move(next);
        ids = std::move(next_ids);
        buffer.clear();
        return count;
    } catch (...) { return -4; }
}

int demo_count() { return static_cast<int>(ids.size()); }
int demo_stride() { return stride; }

// 一次跨语言调用读取全部角色；返回值是连续快照缓冲区，而非内部状态。
const float* demo_read() {
    if (!manager) return nullptr;
    try {
        const auto snapshots = manager->get_snapshots(ids);
        buffer.resize(snapshots.size() * stride);
        for (std::size_t i = 0; i < snapshots.size(); ++i) {
            if (!snapshots[i]) return nullptr;
            const auto& s = snapshots[i].value;
            const auto& t = s.transform;
            const auto& a = s.effective_attributes;
            auto* row = buffer.data() + i * stride;
            row[0] = static_cast<float>(s.id);
            row[1] = s.definition_id == "archer_basic" ? 1.f : 0.f;
            row[2] = t.x; row[3] = t.y; row[4] = t.z; row[5] = t.yaw_rad;
            row[6] = s.health; row[7] = a.max_health; row[8] = s.stamina;
            row[9] = a.attack; row[10] = s.alive ? 1.f : 0.f;
        }
        return buffer.data();
    } catch (...) { return nullptr; }
}

// row 是当前快照行索引，不是通用角色 ID。
int demo_health(int row, float delta) {
    if (!manager || row < 0 || static_cast<std::size_t>(row) >= ids.size()) return -1;
    return static_cast<int>(manager->apply_health_delta(ids[row], delta).error);
}
int demo_modifier(int row, int enabled) {
    if (!manager || row < 0 || static_cast<std::size_t>(row) >= ids.size()) return -1;
    try {
        const auto id = ids[row];
        return static_cast<int>(enabled
            ? manager->set_modifier(id, {"demo_sword", Attribute::attack, ModifierOperation::add, 8})
            : manager->remove_modifiers(id, "demo_sword"));
    } catch (...) { return -4; }
}
int demo_move(int row, float x, float z) {
    if (!manager || row < 0 || static_cast<std::size_t>(row) >= ids.size()) return -1;
    return static_cast<int>(manager->set_transform(ids[row], {x, 0, z, 0}));
}
}
