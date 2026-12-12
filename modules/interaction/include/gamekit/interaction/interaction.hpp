#pragma once

#include <cstdint>
#include <functional>

namespace gamekit::interaction {

using TargetId = std::uint64_t;

struct Candidate {
    TargetId id;
    double distance; // 到目标中心的距离，与半径和触及距离同单位。
    double radius = 0;
    double facing_cos = 1;
    int priority = 0;
    bool available = true;
};

enum class Error { none, invalid_input, not_found, unavailable, out_of_reach, outside_cone };

struct Selection {
    Error error = Error::not_found;
    TargetId id = 0;
    explicit operator bool() const noexcept { return error == Error::none; }
};

struct Query {
    double reach;
    TargetId target = 0; // 非零时只检查指定目标。
    double min_facing_cos = -1;
    bool include_boundary = true; // 仅控制距离上界。

    [[nodiscard]] Error check(const Candidate& candidate) const noexcept;

    // 可直接遍历宿主的查询结果，按需转换为候选。
    template<class Range, class Project = std::identity>
    [[nodiscard]] Selection select(Range&& rows, Project project = {}) const {
        if (!valid()) return {Error::invalid_input};
        Candidate best{};
        Error failure = Error::not_found;
        for (const auto& row : rows) {
            const Candidate candidate = project(row);
            if (target && candidate.id != target) continue;
            const auto error = evaluate(candidate);
            if (target) return {error, error == Error::none ? target : 0};
            if (error != Error::none) {
                if (failure == Error::not_found) failure = error;
            } else if (!best.id || better(candidate, best)) {
                best = candidate;
            }
        }
        if (best.id) return {Error::none, best.id};
        return {failure};
    }

private:
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] Error evaluate(const Candidate& candidate) const noexcept;
    static bool better(const Candidate& candidate, const Candidate& best) noexcept;
};

} // namespace gamekit::interaction
