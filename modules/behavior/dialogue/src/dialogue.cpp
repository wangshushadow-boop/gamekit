#include "gamekit/dialogue/dialogue.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace gamekit::dialogue {
namespace {

bool available(const Choice& choice, std::span<const ConditionId> active) {
    return choice.condition == 0 || std::find(active.begin(), active.end(), choice.condition) != active.end();
}

} // namespace

DialogueGraph::DialogueGraph(std::vector<Node> nodes) {
    if (nodes.empty()) throw std::invalid_argument("empty dialogue graph");
    for (auto& node : nodes) {
        if (!node.id || !nodes_.try_emplace(node.id, std::move(node.choices)).second)
            throw std::invalid_argument("invalid or duplicate dialogue node");
    }
    // 所有节点登记完再检查跳转，允许前向引用和循环。
    for (const auto& [id, choices] : nodes_) {
        if (!valid_choices(choices)) throw std::invalid_argument("invalid dialogue choices");
    }
}

bool DialogueGraph::valid_choices(const std::vector<Choice>& choices) const {
    std::set<ChoiceId> seen;
    for (const auto& choice : choices) {
        if (!choice.id || !seen.insert(choice.id).second || !nodes_.contains(choice.target))
            return false;
    }
    return true;
}

std::optional<Node> DialogueGraph::config(NodeId node) const {
    const auto it = nodes_.find(node);
    if (it == nodes_.end()) return std::nullopt;
    return Node{node, it->second};
}

bool DialogueGraph::validate_config(const Node& node) const {
    return nodes_.contains(node.id) && valid_choices(node.choices);
}

bool DialogueGraph::apply_config(Node node) {
    if (!validate_config(node)) return false;
    nodes_.at(node.id) = std::move(node.choices);
    return true;
}

Options DialogueGraph::options(NodeId node, std::span<const ConditionId> active) const {
    const auto it = nodes_.find(node);
    if (it == nodes_.end()) return {Status::unknown_node, {}};
    if (it->second.empty()) return {Status::ended, {}};

    Options result{Status::blocked, {}};
    for (const auto& choice : it->second) {
        if (available(choice, active)) result.choices.push_back(choice.id);
    }
    if (!result.choices.empty()) result.status = Status::ready;
    return result;
}

std::optional<NodeId> DialogueGraph::choose(NodeId node, ChoiceId choice,
                                             std::span<const ConditionId> active) const {
    const auto it = nodes_.find(node);
    if (it == nodes_.end()) return std::nullopt;
    for (const auto& candidate : it->second) {
        if (candidate.id == choice && available(candidate, active)) return candidate.target;
    }
    return std::nullopt;
}

} // namespace gamekit::dialogue
