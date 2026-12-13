#pragma once

#include "snapshot.hpp"
#include "event.hpp"
#include <optional>
#include <span>
#include <cstddef>

namespace gamekit::status_effect {
// 一个目标持有一组效果，实例编号只在本组内有效。传入 events 时追加本次操作的事件。
class EffectSet {
public:
    // 仅更新已有同编号效果。新规则须容纳所有实例的层数、来源和下次触发倒计时。
    [[nodiscard]] std::optional<EffectConfig> config(EffectId id) const noexcept;
    [[nodiscard]] bool validate_config(const EffectConfig& rules) const noexcept;
    [[nodiscard]] bool apply_config(EffectConfig rules) noexcept;

    // 返回 0 表示拒绝应用。除 independent 外，同一效果按来源合并。
    InstanceId apply(const EffectDefinition& definition, SourceId source = 0, Events* events = nullptr);
    bool remove(InstanceId instance, Events* events = nullptr);
    std::size_t remove_by_effect(EffectId id, Events* events = nullptr);
    std::size_t remove_by_source(SourceId source, Events* events = nullptr);
    std::size_t remove_by_tags(Tags mask, Events* events = nullptr);
    void clear(Events* events = nullptr);

    static constexpr std::size_t max_events_per_step = 65536;
    // paused 指定本次不计时的效果编号，0 表示全部推进。
    bool advance(double dt, Events* events = nullptr, EffectId paused = 0);

    bool contains(EffectId id) const noexcept;
    std::uint32_t stacks(InstanceId instance) const noexcept;
    double remaining(InstanceId instance) const noexcept;
    Tags tags() const noexcept;
    std::span<const EffectInstance> instances() const noexcept { return active_; }

    EffectSnapshot capture() const { return {next_id_, active_}; }
    bool restore(const EffectSnapshot& snapshot);

private:
    InstanceId next_id_ = 1;
    std::vector<EffectInstance> active_;
    const EffectInstance* find(InstanceId instance) const noexcept;
};
}
