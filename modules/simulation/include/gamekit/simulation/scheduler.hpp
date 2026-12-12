#pragma once
#include <cstdint>

namespace gamekit::simulation {
// 宿主用稳定编号分散更新时隙。频率为零表示每步执行。
constexpr bool due(uint64_t tick,uint64_t id,uint32_t base_hz,uint32_t hz) noexcept {
    if(!hz||hz>=base_hz)return true;
    // 先取余再相加，避免大编号溢出。非整除频率每个完整周期也只触发 hz 次。
    const auto phase=(tick%base_hz+id%base_hz)%base_hz;
    return phase*hz%base_hz<hz;
}
}
