#pragma once

#include "gamekit/population/population.hpp"
#include "nautilus/business/industry/construction.hpp"

namespace nautilus::business::civilization::population {

struct Assignment {
    uint64_t resident,facility;
    bool operator==(const Assignment&)const=default;
};

struct WorkforceView {
    uint64_t planet,period;
    gamekit::population::PopulationStats stats;
    std::map<uint64_t,uint64_t> homes; // 居民编号 → 住房编号
    std::vector<Assignment> assignments;
    bool operator==(const WorkforceView&)const=default;
};

class Service {
public:
    bool move_in(uint64_t resident,uint64_t home,const industry::construction::Service&,const HomeCatalog&);
    bool move_out(uint64_t resident);
    // 每星球一处聚居地。依据上期供给人数和环境结果整批换班，空排班表示停工。
    bool advance_settlement(uint64_t planet,uint64_t period,const std::vector<Assignment>& jobs,
        uint64_t supplied_residents,bool habitable,const industry::construction::Service&,const HomeCatalog&);
    std::optional<WorkforceView> view(uint64_t planet)const;
    std::optional<Assignment> assignment(uint64_t resident,uint64_t period)const;
    uint64_t workforce(uint64_t facility,uint64_t period)const;
    bool occupied(uint64_t building)const;
    bool valid_for(const industry::construction::Service&,const HomeCatalog&,
        const std::function<bool(uint64_t)>& valid_planet={})const;
    void forget_planet(uint64_t planet);
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Settlement {
        uint64_t period=0;
        gamekit::population::Population population;
        std::map<uint64_t,uint64_t> homes,jobs;
    };
    std::map<uint64_t,Settlement> settlements_;
    // 迁居后仍保留上次工作周期，防止转到尚未补算的星球重复上岗。
    std::map<uint64_t,uint64_t> last_work_;
};

} // namespace nautilus::business::civilization::population
