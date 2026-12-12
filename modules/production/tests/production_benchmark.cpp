#include "gamekit/production/production.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::production;
    const auto plan = make_plan({"weave", {{"reed", 3}}, {{"basket", 1}}, 1000});
    if (!plan) return 1;
    constexpr unsigned cycles = 10000, capacity = 8;
    ProductionQueue queue;
    JobId id = 0;
    Milliseconds now = 0;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        for (unsigned slot = 0; slot < capacity; ++slot) {
            const auto pending = queue.prepare_start(++id, plan.value, now, capacity);
            if (!pending || queue.commit(pending.value) != Error::none) return 1;
        }
        now += capacity * plan.value.duration_ms;
        while (queue.size()) {
            const auto& job = queue.jobs().front();
            const auto claim = queue.prepare_claim(job.job_id, job.revision, now);
            if (!claim || queue.commit(claim.value) != Error::none) return 1;
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "jobs=" << id << " capacity=" << capacity
              << " elapsed_ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
}
