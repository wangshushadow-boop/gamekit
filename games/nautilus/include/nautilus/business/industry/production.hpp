#pragma once

#include "nautilus/business/industry/construction.hpp"
#include "gamekit/production/queue.hpp"

namespace nautilus::business::civilization {
namespace population { class Service; }
namespace research { class Service; }
}
namespace nautilus::business::industry::supply_networks { class Service; }

namespace nautilus::business::industry::production {

// 前四项表示已结算班次状态，其余只用于排产与交付时的即时拒绝。
enum class Block : uint32_t { none,workforce,power,freight,materials,storage,rejected };

struct JobView {
    uint64_t period=0,now_ms=0,work_ms=0; // 前两项是结算边界，队列只按有效工时 work_ms 计进度。
    Block block=Block::none;
    std::vector<gamekit::production::ProductionJob> jobs;
    bool operator==(const JobView&)const=default;
};

// 地表设施和宿主队列共用配方、等级、调速和排期规则。只写入候选队列。
bool enqueue(gamekit::production::ProductionQueue&,const IndustryConfig&,const ProductionDefinition&,
             uint32_t level,uint64_t job,uint64_t initiator,uint64_t now_ms);

class Service {
public:
    // 宿主在候选副本上入队、取消或领取，物品交割成功后才发布。
    std::optional<gamekit::production::ProductionJob> start(uint64_t facility,uint64_t character,uint64_t now_ms,
        const construction::Service&,const IndustryConfig&,const civilization::research::Service&,
        uint64_t project=0,uint64_t technology=0);
    std::optional<std::vector<gamekit::production::Ingredient>> finish(uint64_t facility,uint64_t character,
        uint64_t job,uint64_t revision,bool cancel);
    // 断供也结算该期，只有未阻塞的候选需要宿主同步核销供给。
    bool advance(uint64_t facility,uint64_t period,uint64_t now_ms,const construction::Service&,
        const civilization::population::Service&,const supply_networks::Service&);
    // 没有新班次时仅封闭空闲区间，未来供给不能追溯到这个区间。
    bool idle_until(uint64_t facility,uint64_t now_ms);
    std::optional<JobView> view(uint64_t facility)const;
    bool occupied(uint64_t facility)const;
    bool references(uint64_t character)const;
    void forget_planet(uint64_t planet);
    bool valid_for(const construction::Service&,const IndustryConfig&,
                   const std::function<bool(uint64_t)>& valid_character)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Line {
        uint64_t planet=0;
        JobView state;
    };
    uint64_t next_id_=1;
    std::map<uint64_t,Line> lines_;
};

} // namespace nautilus::business::industry::production
