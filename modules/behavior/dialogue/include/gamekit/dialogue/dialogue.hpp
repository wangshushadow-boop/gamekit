#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::dialogue {

using NodeId = std::uint32_t;
using ChoiceId = std::uint32_t;
using ConditionId = std::uint32_t;

struct Choice {
    ChoiceId id{};
    NodeId target{};
    ConditionId condition{}; // 0 表示无条件。
};

struct Node {
    NodeId id{};
    std::vector<Choice> choices;
};

enum class Status { unknown_node, ended, blocked, ready };

struct Options {
    Status status{};
    std::vector<ChoiceId> choices;
};

class DialogueGraph {
public:
    // 图只保存定义，非法定义抛出 std::invalid_argument。
    explicit DialogueGraph(std::vector<Node> nodes);

    // 条件仅在调用期间借用，多个会话可并发查询。
    [[nodiscard]] Options options(NodeId node, std::span<const ConditionId> active = {}) const;
    [[nodiscard]] std::optional<NodeId> choose(NodeId node, ChoiceId choice,
                                               std::span<const ConditionId> active = {}) const;
private:
    std::map<NodeId, std::vector<Choice>> nodes_;
};

} // namespace gamekit::dialogue
