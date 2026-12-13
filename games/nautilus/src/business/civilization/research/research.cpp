#include "nautilus/business/civilization/research.hpp"
#include "gamekit/objective/objective.hpp"
#include <bit>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::research {
namespace {
namespace access=gamekit::access_control;
constexpr access::PermissionMask use=1,manage=2;
constexpr access::AccessRules rules{use|manage,0,use,manage,SIZE_MAX};
constexpr uint32_t materials=NAUTILUS_FOUND_BERRY|NAUTILUS_FOUND_WOOD|NAUTILUS_FOUND_STONE;
}

bool Service::start_project(uint64_t project,uint64_t owner,const std::vector<gamekit::research::Technology>& technologies){
    if(!project||!owner||technologies.empty()||projects_.contains(project))return false;
    try{
        projects_.emplace(project,Project{owner,gamekit::research::ResearchTree(technologies),
                                          access::AccessControl(rules),{},{}});
    }catch(const std::invalid_argument&){return false;}
    return true;
}

bool Service::authorize(uint64_t project,uint64_t owner,uint64_t member,bool enabled){
    auto it=projects_.find(project);
    if(it==projects_.end()||it->second.owner!=owner||!member||member==owner)return false;
    auto& collaborators=it->second.collaborators;
    return enabled?collaborators.insert(member).second:collaborators.erase(member)!=0;
}

bool Service::advance_research(uint64_t project,uint64_t contributor,uint64_t fact_id,uint64_t technology,
                               const expedition::exploration::Fact& sample,uint32_t quantity){
    auto it=projects_.find(project);
    if(it==projects_.end()||sample.character!=contributor)return false;
    auto& p=it->second;
    if(p.owner!=contributor&&!p.collaborators.contains(contributor))return false;
    return record(p,{fact_id,technology,sample,quantity});
}

bool Service::record(Project& p,const Input& input){
    const auto& sample=input.sample;
    if(!input.fact_id||facts_.contains(input.fact_id)||!sample.fact_id||!sample.character||!sample.planet||
       !std::has_single_bit(sample.discovery)||!(materials&sample.discovery))return false;
    // 一件样本贡献一点，超额整笔拒绝，避免扣掉未计入进度的实物。
    const auto progress=p.tree.progress(input.technology);
    if(!progress||input.quantity>progress->required-progress->points)return false;
    const auto result=p.tree.advance(input.technology,input.quantity);
    if(result==gamekit::research::AdvanceResult::rejected)return false;
    if(result==gamekit::research::AdvanceResult::unlocked){
        // 成果归项目发起人，协作者的投入权不含使用权或转授权。
        if(p.licenses.create(input.technology,access::AccessScope::private_access,p.owner)!=access::Error::none)
            throw std::logic_error("重复登记已解锁技术");
    }
    facts_.insert(input.fact_id);
    p.inputs.push_back(input);
    return true;
}

bool Service::grant(uint64_t project,uint64_t owner,uint64_t technology,uint64_t member,bool enabled){
    auto it=projects_.find(project);
    if(it==projects_.end())return false;
    auto& licenses=it->second.licenses;
    const auto* policy=licenses.policy(technology);
    if(!policy||policy->grants.contains(member)==enabled)return false;
    const auto result=enabled?licenses.grant(technology,{owner},policy->revision,member,use)
                             :licenses.revoke(technology,{owner},policy->revision,member);
    return result==access::Error::none;
}

bool Service::allows(uint64_t project,uint64_t technology,uint64_t member)const{
    const auto it=projects_.find(project);
    return it!=projects_.end()&&it->second.licenses.allows(technology,{member},use);
}

std::optional<TechnologyView> Service::view(uint64_t project,uint64_t technology)const{
    const auto it=projects_.find(project);
    if(it==projects_.end())return {};
    const auto& p=it->second;
    const auto progress=p.tree.progress(technology);
    if(!progress)return {};
    TechnologyView result{p.owner,*progress,{},{},0,p.collaborators};
    gamekit::objective::Discovery samples(materials);
    for(const auto& input:p.inputs){
        if(input.technology!=technology)continue;
        samples.discover(input.sample.discovery);
        result.contributions[input.sample.character]+=input.quantity;
    }
    result.samples=static_cast<uint32_t>(samples.capture().found);
    if(const auto* policy=p.licenses.policy(technology))
        for(const auto& [member,rights]:policy->grants)result.licenses.insert(member);
    return result;
}

std::map<uint64_t,TechnologyView> Service::projects(uint64_t character,uint64_t technology)const{
    std::map<uint64_t,TechnologyView> result;
    for(const auto& [id,p]:projects_){
        if(p.owner!=character&&!p.collaborators.contains(character)&&!allows(id,technology,character))continue;
        if(auto project=view(id,technology))result.emplace(id,std::move(*project));
    }
    return result;
}

bool Service::valid_characters(const std::function<bool(uint64_t)>& valid)const{
    for(const auto& [id,p]:projects_){
        if(!valid(p.owner))return false;
        for(auto member:p.collaborators)if(!valid(member))return false;
        for(const auto& input:p.inputs)if(!valid(input.sample.character))return false;
        for(const auto& [tech,policy]:p.licenses.capture().policies)
            for(const auto& [member,rights]:policy.grants)if(!valid(member))return false;
    }
    return true;
}

bool Service::references(uint64_t character)const{
    return !valid_characters([=](uint64_t id){return id!=character;});
}

bool Service::valid_for(const expedition::exploration::Service& exploration,
                        const std::function<bool(uint64_t)>& valid_character)const{
    if(!valid_character||!valid_characters(valid_character))return false;
    for(const auto& [id,p]:projects_)
        for(const auto& input:p.inputs)
            if(exploration.fact(input.sample.fact_id)!=input.sample)return false;
    return true;
}

YAML::Node Service::save()const{
    YAML::Node rows(YAML::NodeType::Sequence);
    for(const auto& [id,p]:projects_){
        YAML::Node row,techs(YAML::NodeType::Sequence),inputs(YAML::NodeType::Sequence);
        row["project"]=id;
        row["owner"]=p.owner;
        row["collaborators"]=std::vector<uint64_t>(p.collaborators.begin(),p.collaborators.end());
        for(const auto& tech:p.tree.capture().technologies){
            YAML::Node item,licenses(YAML::NodeType::Sequence);
            item["id"]=tech.id;
            item["required"]=tech.required;
            item["prerequisites"]=tech.prerequisites;
            if(const auto* policy=p.licenses.policy(tech.id))
                for(const auto& [member,rights]:policy->grants)licenses.push_back(member);
            item["licenses"]=licenses;
            techs.push_back(item);
        }
        for(const auto& input:p.inputs){
            YAML::Node item;
            item["fact_id"]=input.fact_id;
            item["technology"]=input.technology;
            item["sample"]=input.sample.fact_id;
            item["character"]=input.sample.character;
            item["planet"]=input.sample.planet;
            item["discovery"]=input.sample.discovery;
            item["quantity"]=input.quantity;
            inputs.push_back(item);
        }
        row["technologies"]=techs;
        row["inputs"]=inputs;
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& snapshot){
    if(!snapshot.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:snapshot){
            if(!row.IsMap()||row.size()!=5||!row["technologies"].IsSequence()||
               !row["collaborators"].IsSequence()||!row["inputs"].IsSequence())return false;
            const auto id=row["project"].as<uint64_t>(),owner=row["owner"].as<uint64_t>();
            std::vector<gamekit::research::Technology> techs;
            for(const auto& tech:row["technologies"]){
                if(!tech.IsMap()||tech.size()!=4||!tech["licenses"].IsSequence())return false;
                techs.push_back({tech["id"].as<uint64_t>(),tech["required"].as<uint64_t>(),
                                 tech["prerequisites"].as<std::vector<uint64_t>>()});
            }
            if(!candidate.start_project(id,owner,techs))return false;
            for(const auto& member:row["collaborators"])
                if(!candidate.authorize(id,owner,member.as<uint64_t>(),true))return false;
            // 按提交顺序重建前置、进度和去重索引。撤回协作资格不抹去已结算的贡献。
            auto& p=candidate.projects_.at(id);
            for(const auto& item:row["inputs"]){
                if(!item.IsMap()||item.size()!=7)return false;
                const expedition::exploration::Fact sample{item["sample"].as<uint64_t>(),item["character"].as<uint64_t>(),
                    item["planet"].as<uint64_t>(),item["discovery"].as<uint32_t>()};
                if(!candidate.record(p,{item["fact_id"].as<uint64_t>(),item["technology"].as<uint64_t>(),
                                        sample,item["quantity"].as<uint32_t>()}))return false;
            }
            for(const auto& tech:row["technologies"])
                for(const auto& member:tech["licenses"])
                    if(!candidate.grant(id,owner,tech["id"].as<uint64_t>(),member.as<uint64_t>(),true))return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::research
