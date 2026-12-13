#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gamekit::faction {

using Tick = std::uint64_t;
enum class Relation { neutral, friendly, hostile };
enum class Direction { one_way, both };

struct RelationRule {
    std::string source;
    std::string target;
    Relation relation = Relation::neutral;
    Direction direction = Direction::one_way;
    bool operator==(const RelationRule&) const = default;
};

struct RelationOverride {
    std::string source;
    std::string target;
    Relation relation = Relation::neutral;
    Tick expires_at = 0;
    bool operator==(const RelationOverride&) const = default;
};

struct RelationChange {
    std::string source;
    std::string target;
    Relation before;
    Relation after;
    Tick tick;
    bool operator==(const RelationChange&) const = default;
};

struct FactionSnapshot {
    std::vector<std::string> factions;
    std::vector<RelationRule> rules;
    Tick now = 0;
    std::vector<RelationOverride> overrides;
    bool operator==(const FactionSnapshot&) const = default;
};

class FactionRelations {
public:
    // 构造时复制并校验全部定义，非法配置抛出 std::invalid_argument。
    explicit FactionRelations(const std::vector<std::string>& factions,
                              std::vector<RelationRule> rules = {});

    // 只替换全部关系规则，登记的阵营标识不变。
    [[nodiscard]] std::vector<RelationRule> config() const { return rules_; }
    [[nodiscard]] bool validate_config(const std::vector<RelationRule>& rules) const;
    // changes 非空时，成功写入本次实际变化的有向关系，失败保留原输出。
    [[nodiscard]] bool apply_config(std::vector<RelationRule> rules,
                                    std::vector<RelationChange>* changes = nullptr);

    // 宿主先推进绝对刻度，再提交覆盖。每个方向只保留最后一次覆盖。
    [[nodiscard]] bool advance(Tick now, std::vector<RelationChange>* changes = nullptr);
    [[nodiscard]] bool set_override(const RelationRule& rule, Tick expires_at,
                                    std::vector<RelationChange>* changes = nullptr);
    [[nodiscard]] FactionSnapshot capture() const;
    [[nodiscard]] bool restore(FactionSnapshot snapshot);

    [[nodiscard]] bool contains(std::string_view id) const noexcept;
    // 已登记的同阵营友好。未知阵营和未声明的跨阵营关系均为中立。
    [[nodiscard]] Relation relation(std::string_view source, std::string_view target) const noexcept;

private:
    using Targets = std::map<std::string, Relation, std::less<>>;
    using Index = std::map<std::string, Targets, std::less<>>;
    [[nodiscard]] std::vector<std::string> faction_ids() const;
    [[nodiscard]] Index empty_index() const;
    [[nodiscard]] static std::string index_rules(Index& index, const std::vector<RelationRule>& rules);

    Index factions_;
    std::vector<RelationRule> rules_;
    Tick now_ = 0;
    std::vector<RelationOverride> overrides_;
};

} // namespace gamekit::faction
