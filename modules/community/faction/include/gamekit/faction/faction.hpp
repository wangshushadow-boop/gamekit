#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gamekit::faction {

enum class Relation { neutral, friendly, hostile };
enum class Direction { one_way, both };

struct RelationRule {
    std::string source;
    std::string target;
    Relation relation = Relation::neutral;
    Direction direction = Direction::one_way;
};

class FactionRelations {
public:
    // 构造时复制并校验全部定义，非法配置抛出 std::invalid_argument。
    explicit FactionRelations(const std::vector<std::string>& factions,
                              const std::vector<RelationRule>& rules = {});

    [[nodiscard]] bool contains(std::string_view id) const noexcept;
    // 已登记的同阵营友好。未知阵营和未声明的跨阵营关系均为中立。
    [[nodiscard]] Relation relation(std::string_view source, std::string_view target) const noexcept;

private:
    using Targets = std::map<std::string, Relation, std::less<>>;
    std::map<std::string, Targets, std::less<>> factions_;
};

} // namespace gamekit::faction
