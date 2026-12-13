#pragma once

#include <cstdint>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace gamekit::objective {

struct Contribution {
    std::uint64_t source_id = 0;
    std::uint64_t round = 0;
    std::uint64_t participant = 0;
    std::uint64_t kind = 0;
    std::uint64_t fact_id = 0;
    std::uint64_t amount = 0;
    bool operator==(const Contribution&) const = default;
};

enum class ContributionResult { recorded, duplicate, conflict, invalid, wrong_source, wrong_round, overflow };

// 每个来源每轮独立记账，宿主只提交本轮允许计入的事实。
class ContributionLedger {
public:
    struct Snapshot {
        std::uint64_t source_id, round;
        std::vector<Contribution> facts;
        bool operator==(const Snapshot&) const = default;
    };

    ContributionLedger(std::uint64_t source_id, std::uint64_t round) : source_id_(source_id), round_(round) {
        if (!source_id || !round) throw std::invalid_argument("contribution source and round must be positive");
    }

    [[nodiscard]] ContributionResult record(const Contribution& fact) {
        using enum ContributionResult;
        if (fact.source_id != source_id_) return wrong_source;
        if (fact.round != round_) return wrong_round;
        if (!fact.participant || !fact.kind || !fact.fact_id || !fact.amount) return invalid;

        auto& group = groups_[{fact.participant, fact.kind}];
        // 先查重，即使合计已达上限，重试也能识别原事实。
        const auto existing = group.facts.find(fact.fact_id);
        if (existing != group.facts.end()) return existing->second == fact.amount ? duplicate : conflict;
        if (fact.amount > std::numeric_limits<std::uint64_t>::max() - group.total) return overflow;
        group.facts.emplace(fact.fact_id, fact.amount);
        group.total += fact.amount;
        return recorded;
    }

    [[nodiscard]] std::uint64_t total(std::uint64_t participant, std::uint64_t kind) const noexcept {
        const auto group = groups_.find({participant, kind});
        return group == groups_.end() ? 0 : group->second.total;
    }

    [[nodiscard]] Snapshot capture() const {
        Snapshot snapshot{source_id_, round_, {}};
        for (const auto& [key, group] : groups_) {
            const auto [participant, kind] = key;
            for (const auto& [id, amount] : group.facts) {
                snapshot.facts.push_back({source_id_, round_, participant, kind, id, amount});
            }
        }
        return snapshot;
    }

    [[nodiscard]] bool restore(const Snapshot& saved) {
        if (saved.source_id != source_id_ || saved.round != round_) return false;
        // 只保存原始事实。全部重放通过后再替换，避免半份快照覆盖有效进度。
        ContributionLedger rebuilt(source_id_, round_);
        for (const auto& fact : saved.facts) {
            if (rebuilt.record(fact) != ContributionResult::recorded) return false;
        }
        groups_.swap(rebuilt.groups_);
        return true;
    }

private:
    struct Group {
        std::uint64_t total = 0;
        std::map<std::uint64_t, std::uint64_t> facts;
    };
    std::uint64_t source_id_, round_;
    std::map<std::pair<std::uint64_t, std::uint64_t>, Group> groups_;
};

} // namespace gamekit::objective
