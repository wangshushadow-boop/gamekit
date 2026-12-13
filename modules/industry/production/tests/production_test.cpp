#include "gamekit/production/production.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::production;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Recipe recipe{"mill", {{"grain", 3}, {"water", 1}}, {{"flour", 2}, {"bran", 1}}, 0};
    const auto instant = make_plan(recipe, 2);
    CHECK(instant && instant.value.inputs.front().quantity == 6 && instant.value.outputs.back().quantity == 2);
    ProductionQueue queue, other;
    CHECK(queue.prepare_start(1, instant.value, 0, 3).error == Error::invalid_argument);
    CHECK(!make_plan(recipe, 0) && !make_plan(recipe, 1, -1));
    CHECK(!make_plan(recipe, 1, std::numeric_limits<double>::quiet_NaN()));
    CHECK(make_plan(recipe, UINT32_MAX).error == Error::overflow);
    recipe.inputs.push_back({"grain", 1});
    CHECK(!make_plan(recipe));
    recipe.inputs.pop_back();
    recipe.duration_ms = 100;
    const auto plan = make_plan(recipe, 2, 3);
    CHECK(plan && plan.value.duration_ms == 67);
    CHECK(queue.prepare_start(1, plan.value, UINT64_MAX - 20, 1).error == Error::overflow);
    const auto start = queue.prepare_start(1, plan.value, 10, 3, 11);
    CHECK(start && !queue.size() && start.value.items().size() == 2);
    CHECK(other.commit(start.value) == Error::stale);
    CHECK(queue.commit(start.value) == Error::none && queue.commit(start.value) == Error::stale);
    CHECK(queue.get_job(1)->initiator == 11 && queue.get_job(1)->progress(10) == 0);
    CHECK(queue.get_job(1)->remaining_ms(10) == 67 && queue.get_job(1)->progress(77) == 1);
    CHECK(queue.prepare_claim(1, 1, 76).error == Error::not_ready);
    CHECK(queue.prepare_cancel(1, 1, 77).error == Error::already_ready);
    CHECK(queue.prepare_start(1, plan.value, 11, 3).error == Error::stale);
    for (JobId id : {2, 3}) {
        const auto append = queue.prepare_start(id, plan.value, 11, 3);
        CHECK(append && append.value.state() == JobState::queued && queue.commit(append.value) == Error::none);
    }
    CHECK(queue.get_job(3)->started_at_ms == 144);
    CHECK(queue.prepare_start(4, plan.value, 500, 3).error == Error::full);
    const auto original = queue.capture();
    const auto first = queue.prepare_cancel(1, 1, 30);
    const auto middle = queue.prepare_cancel(2, 1, 30);
    CHECK(first && middle && first.value.items().front().quantity == 6);
    CHECK(queue.commit(middle.value) == Error::none && queue.commit(first.value) == Error::stale);
    CHECK(queue.get_job(1)->started_at_ms == 10 && queue.get_job(3)->started_at_ms == 77);
    CHECK(queue.prepare_cancel(3, 1, 30).error == Error::stale);
    const auto cancel = queue.prepare_cancel(1, 1, 30);
    CHECK(cancel && queue.commit(cancel.value) == Error::none);
    CHECK(queue.get_job(3)->started_at_ms == 30 && queue.get_job(3)->revision == 3);
    CHECK(queue.restore(original, 3) && queue.commit(first.value) == Error::stale);
    auto bad = original;
    bad.jobs[1].started_at_ms = 11;
    CHECK(!queue.restore(bad, 3) && !queue.restore(original, 2));
    bad = original;
    bad.jobs.back().job_id = 1;
    CHECK(!queue.restore(bad, 3) && queue.capture() == original);
    recipe.outputs.clear();
    const auto claim = queue.prepare_claim(1, 1, 999);
    CHECK(claim && claim.value.items().front().quantity == 4);
    // 满包时宿主不提交，成品和后续排期均保留。
    CHECK(queue.capture() == original);
    CHECK(queue.commit(claim.value) == Error::none && queue.commit(claim.value) == Error::stale);
    CHECK(!queue.prepare_claim(1, 1, 999) && queue.get_job(2)->started_at_ms == 77);
}
