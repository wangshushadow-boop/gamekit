#pragma once

#include "gamekit/access_control/access_control.hpp"
#include "gamekit/research/research.hpp"
#include "nautilus/business/expedition/exploration.hpp"
#include <set>

namespace nautilus::business::civilization::research {

struct TechnologyView {
    uint64_t owner;
    gamekit::research::Progress progress;
    std::map<uint64_t,uint64_t> contributions;
    std::set<uint64_t> licenses;
    uint32_t samples=0;
    std::set<uint64_t> collaborators;
};

class Service {
public:
    bool start_project(uint64_t project,uint64_t owner,const std::vector<gamekit::research::Technology>& technologies);
    bool authorize(uint64_t project,uint64_t owner,uint64_t member,bool enabled);
    // 勘探事实用于鉴定样本，独立的投入编号用于去重。宿主按样本种类扣料，与候选进度一并提交。
    bool advance_research(uint64_t project,uint64_t contributor,uint64_t fact_id,uint64_t technology,
                          const expedition::exploration::Fact& sample,uint32_t quantity);
    bool grant(uint64_t project,uint64_t owner,uint64_t technology,uint64_t member,bool enabled);
    bool allows(uint64_t project,uint64_t technology,uint64_t member)const;
    std::optional<TechnologyView> view(uint64_t project,uint64_t technology)const;
    std::map<uint64_t,TechnologyView> projects(uint64_t character,uint64_t technology)const;
    bool references(uint64_t character)const;
    bool valid_for(const expedition::exploration::Service&,const std::function<bool(uint64_t)>& valid_character)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Input {
        uint64_t fact_id,technology;
        expedition::exploration::Fact sample;
        uint32_t quantity;
    };
    struct Project {
        uint64_t owner;
        gamekit::research::ResearchTree tree;
        gamekit::access_control::AccessControl licenses;
        std::set<uint64_t> collaborators;
        std::vector<Input> inputs;
    };
    bool record(Project&,const Input&);
    bool valid_characters(const std::function<bool(uint64_t)>&)const;
    std::map<uint64_t,Project> projects_;
    std::set<uint64_t> facts_;
};

} // namespace nautilus::business::civilization::research
