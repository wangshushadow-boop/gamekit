#include "gamekit/production/queue.hpp"
#include <algorithm>
#include <limits>
#include <utility>

namespace gamekit::production {
namespace {
constexpr auto max_time = std::numeric_limits<Milliseconds>::max();
constexpr auto max_revision = std::numeric_limits<std::uint64_t>::max();
}

bool ProductionJob::valid() const noexcept {
    return job_id && revision && plan.valid() && plan.duration_ms && started_at_ms <= max_time - plan.duration_ms;
}

const ProductionJob* ProductionQueue::get_job(JobId id) const noexcept {
    for (const auto& job : jobs()) if (job.job_id == id) return &job;
    return nullptr;
}

Result<PendingChange> ProductionQueue::prepare_start(JobId id, const ProductionPlan& plan,
    Milliseconds now, std::size_t capacity, std::uint64_t initiator) const {
    if (!id || !plan.valid() || !plan.duration_ms || !capacity) return {Error::invalid_argument};
    if (id <= current_->last_id) return {Error::stale};
    if (full(capacity)) return {Error::full};
    const auto start = size() ? std::max(now, jobs().back().ready_at_ms()) : now;
    if (start > max_time - plan.duration_ms) return {Error::overflow};

    PendingChange change;
    change.before_ = current_;
    change.job_ = {id, initiator, 1, start, plan};
    change.state_ = change.job_.state(now);
    auto next = std::make_shared<ProductionSnapshot>(*current_);
    next->last_id = id;
    next->jobs.push_back(change.job_);
    change.after_ = std::move(next);
    return {Error::none, std::move(change)};
}

Result<PendingChange> ProductionQueue::prepare_claim(JobId id, std::uint64_t revision, Milliseconds now) const {
    return close(id, revision, now, JobState::claimed);
}
Result<PendingChange> ProductionQueue::prepare_cancel(JobId id, std::uint64_t revision, Milliseconds now) const {
    return close(id, revision, now, JobState::cancelled);
}

Result<PendingChange> ProductionQueue::close(JobId id, std::uint64_t revision, Milliseconds now, JobState terminal) const {
    const auto* job = get_job(id);
    if (!job) return {Error::not_found};
    if (job->revision != revision) return {Error::stale};
    const bool ready = job->state(now) == JobState::ready;
    if (terminal == JobState::claimed && !ready) return {Error::not_ready};
    if (terminal == JobState::cancelled && ready) return {Error::already_ready};
    if (revision == max_revision) return {Error::overflow};

    PendingChange change;
    change.before_ = current_;
    change.job_ = *job;
    ++change.job_.revision;
    change.state_ = terminal;
    auto next = std::make_shared<ProductionSnapshot>(*current_);
    auto following = next->jobs.erase(next->jobs.begin() + (job - jobs().data()));
    if (terminal == JobState::cancelled) {
        // 只提前被取消任务之后的排队项。已开工任务和单项耗时均不变。
        auto start = now;
        if (following != next->jobs.begin()) start = std::max(start, (following - 1)->ready_at_ms());
        for (; following != next->jobs.end(); ++following) {
            if (following->started_at_ms > start) {
                if (following->revision >= max_revision - 1) return {Error::overflow};
                following->started_at_ms = start;
                ++following->revision;
            }
            start = following->ready_at_ms();
        }
    }
    change.after_ = std::move(next);
    return {Error::none, std::move(change)};
}

Error ProductionQueue::commit(const PendingChange& change) noexcept {
    if (current_ != change.before_ || !change.after_) return Error::stale;
    current_ = change.after_;
    return Error::none;
}

bool ProductionQueue::restore(const ProductionSnapshot& snapshot, std::size_t capacity) {
    if (!capacity || snapshot.jobs.size() > capacity) return false;
    JobId previous = 0;
    Milliseconds end = 0;
    for (const auto& job : snapshot.jobs) {
        if (!job.valid() || job.revision == max_revision || job.job_id <= previous ||
            job.job_id > snapshot.last_id || job.started_at_ms < end) return false;
        previous = job.job_id;
        end = job.ready_at_ms();
    }
    // 即使恢复内容相同，也使恢复前准备的操作失效。
    current_ = std::make_shared<ProductionSnapshot>(snapshot);
    return true;
}
}
