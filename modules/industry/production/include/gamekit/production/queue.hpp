#pragma once

#include "snapshot.hpp"
#include <memory>
#include <span>
#include <cstddef>

namespace gamekit::production {
// 准备阶段完成分配和重排。宿主只能查看计划和本次需要扣除或发放的物品。
class PendingChange {
public:
    const ProductionJob& job() const noexcept { return job_; }
    JobState state() const noexcept { return state_; }
    std::span<const Ingredient> items() const noexcept {
        return state_ == JobState::claimed ? job_.plan.outputs : job_.plan.inputs;
    }

private:
    friend class ProductionQueue;
    std::shared_ptr<const ProductionSnapshot> before_, after_;
    ProductionJob job_;
    JobState state_ = JobState::queued;
};

class ProductionQueue {
public:
    ProductionQueue() = default;
    ProductionQueue(const ProductionQueue&) = delete;
    ProductionQueue& operator=(const ProductionQueue&) = delete;

    std::span<const ProductionJob> jobs() const noexcept { return current_->jobs; }
    std::size_t size() const noexcept { return current_->jobs.size(); }
    bool full(std::size_t capacity) const noexcept { return size() >= capacity; }
    const ProductionJob* get_job(JobId id) const noexcept;
    [[nodiscard]] Result<Config> config(JobId id) const noexcept;
    [[nodiscard]] Error validate_config(JobId id, Milliseconds now, const Config& config) const;
    [[nodiscard]] Error apply_config(JobId id, Milliseconds now, Config config);

    [[nodiscard]] Result<PendingChange> prepare_start(JobId id, const ProductionPlan& plan,
        Milliseconds now, std::size_t capacity, std::uint64_t initiator = 0) const;
    [[nodiscard]] Result<PendingChange> prepare_claim(JobId id, std::uint64_t revision, Milliseconds now) const;
    [[nodiscard]] Result<PendingChange> prepare_cancel(JobId id, std::uint64_t revision, Milliseconds now) const;

    // 宿主在同一事务内调用。校验通过后只切换已准备好的只读状态。
    [[nodiscard]] Error commit(const PendingChange& change) noexcept;

    ProductionSnapshot capture() const { return *current_; }
    bool restore(const ProductionSnapshot& snapshot, std::size_t capacity);

private:
    Result<std::shared_ptr<const ProductionSnapshot>> prepare_config(JobId id, Milliseconds now, Config config) const;
    Result<PendingChange> close(JobId id, std::uint64_t revision, Milliseconds now, JobState terminal) const;
    std::shared_ptr<const ProductionSnapshot> current_ = std::make_shared<ProductionSnapshot>();
};
}
