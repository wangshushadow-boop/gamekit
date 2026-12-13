#include "gamekit/production/queue.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace gamekit::production {
namespace {
constexpr auto max_time = std::numeric_limits<Milliseconds>::max();
constexpr auto max_revision = std::numeric_limits<std::uint64_t>::max();

Result<Milliseconds> deadline(const ProductionJob& job) noexcept {
    if (job.elapsed_ms > max_time - job.started_at_ms) return {Error::overflow};
    const auto anchor = job.started_at_ms + job.elapsed_ms;
    auto duration = job.plan.duration_ms;
    if (job.completed_ms != 0 || job.config.speed != 1) {
        const auto remaining = std::ceil((duration - job.completed_ms) / job.config.speed);
        if (!(remaining > 0 && remaining < 0x1p64L)) return {Error::overflow};
        duration = static_cast<Milliseconds>(remaining);
    }
    if (duration > max_time - anchor) return {Error::overflow};
    return {Error::none, anchor + duration};
}

long double completed(const ProductionJob& job, Milliseconds now) noexcept {
    const auto anchor = job.started_at_ms + job.elapsed_ms;
    if (now <= anchor) return job.completed_ms;
    return job.completed_ms + static_cast<long double>(now - anchor) * job.config.speed;
}

Error reschedule(std::span<ProductionJob> following, Milliseconds start) noexcept {
    for (auto& job : following) {
        if (job.started_at_ms != start) {
            if (job.elapsed_ms) return Error::invalid_argument;
            if (job.revision >= max_revision - 1) return Error::overflow;
            job.started_at_ms = start;
            ++job.revision;
        }
        const auto end = deadline(job);
        if (!end) return end.error;
        start = end.value;
    }
    return Error::none;
}
}

bool ProductionJob::valid() const noexcept {
    return job_id && revision && plan.valid() && plan.duration_ms &&
        std::isfinite(config.speed) && config.speed > 0 &&
        completed_ms >= 0 && completed_ms < plan.duration_ms &&
        (elapsed_ms == 0) == (completed_ms == 0) && deadline(*this);
}

Milliseconds ProductionJob::ready_at_ms() const noexcept {
    return deadline(*this).value;
}

double ProductionJob::progress(Milliseconds now) const noexcept {
    if (now >= ready_at_ms()) return 1;
    if (now <= started_at_ms) return 0;
    return static_cast<double>(completed(*this, now) / plan.duration_ms);
}

const ProductionJob* ProductionQueue::get_job(JobId id) const noexcept {
    for (const auto& job : jobs()) if (job.job_id == id) return &job;
    return nullptr;
}

Result<Config> ProductionQueue::config(JobId id) const noexcept {
    const auto* job = get_job(id);
    if (!job) return {Error::not_found};
    return {Error::none, job->config};
}

Result<std::shared_ptr<const ProductionSnapshot>> ProductionQueue::prepare_config(
    JobId id, Milliseconds now, Config config) const {
    const auto* job = get_job(id);
    if (!job) return {Error::not_found};
    if (!std::isfinite(config.speed) || config.speed <= 0) return {Error::invalid_argument};
    if (job->elapsed_ms && now < job->started_at_ms + job->elapsed_ms) return {Error::invalid_argument};
    if (job->state(now) == JobState::ready) return {Error::already_ready};
    if (job->config == config) return {Error::none, current_};
    if (job->revision >= max_revision - 1) return {Error::overflow};

    // 先按旧速度结算到当前时刻，再在候选快照中重排所有尚未开工的后续任务。
    auto next = std::make_shared<ProductionSnapshot>(*current_);
    const auto index = static_cast<std::size_t>(job - jobs().data());
    auto& updated = next->jobs[index];
    updated.completed_ms = completed(*job, now);
    updated.elapsed_ms = std::max(now, job->started_at_ms) - job->started_at_ms;
    updated.config = config;
    ++updated.revision;
    const auto end = deadline(updated);
    if (!end) return {end.error};
    if (end.value != job->ready_at_ms()) {
        const auto error = reschedule(std::span(next->jobs).subspan(index + 1), end.value);
        if (error != Error::none) return {error};
    }
    return {Error::none, std::move(next)};
}

Error ProductionQueue::validate_config(JobId id, Milliseconds now, const Config& config) const {
    return prepare_config(id, now, config).error;
}

Error ProductionQueue::apply_config(JobId id, Milliseconds now, Config config) {
    auto next = prepare_config(id, now, config);
    if (next) current_ = std::move(next.value);
    return next.error;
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
        const auto error = reschedule({following, next->jobs.end()}, start);
        if (error != Error::none) return {error};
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
