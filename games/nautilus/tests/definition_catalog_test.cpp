#include "nautilus/rules/config_document.hpp"
#include "../rules/definition_catalog.hpp"
#include <iostream>
#include <stdexcept>

using namespace nautilus;
namespace {
void require(bool ok){if(!ok)throw std::runtime_error("定义目录断言失败");}
template<class F> void rejects(F f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("错误定义被接受");
}
void inheritance(){
    auto rows=YAML::Load(R"(
- {id: child, extends: parent, stats: {health: 15}, gear: [shield]}
- {id: parent, abstract: true, stats: {health: 5, attack: 2}, gear: [sword, helmet]}
- {id: sibling, extends: parent}
)");
    const auto result=resolve_definitions(rows,"actors");
    require(result.size()==2&&result[0]["id"].Scalar()=="child");
    require(result[0]["stats"]["health"].as<int>()==15&&result[0]["stats"]["attack"].as<int>()==2);
    require(result[0]["gear"].size()==1&&!result[0]["extends"]&&!result[0]["abstract"]);
    require(result[1]["stats"]["health"].as<int>()==5&&result[1]["gear"].size()==2);
    for(const auto* bad:{"[{id: a}, {id: a}]","[{id: a, extends: b}]","[{id: a, extends: b},{id: b, extends: a}]",
                         "[{id: a, abstract: true, extends: a}]","[{id: ''}]","[{abstract: true}]"})
        rejects([&]{resolve_definitions(YAML::Load(bad),"actors");});
    YAML::Node chain=YAML::Load("[{id: 1}]");
    for(int id=2;id<=34;++id){
        YAML::Node entry;
        entry["id"]=id;
        entry["extends"]=id-1;
        chain.push_back(entry);
    }
    rejects([&]{resolve_definitions(chain,"actors");});
}
void updates(const std::filesystem::path& root){
    const auto original=load_documents(root);
    auto candidate=original;
    // 先覆盖子系的继承字段，再变更跨文件父模板，子系其他字段仍随父模板改变。
    candidate.update("definitions.monsters[nautilus_beast].attributes.max_health","17");
    candidate.update("definitions.monsters[wildlife_base].attributes.max_health","20");
    candidate.update("definitions.players[actor_base].attributes.defense","3");
    {
        ConfigScope scope(root,candidate);
        require(load_section(root,"progression.character[nautilus_beast].attributes.max_health").as<int>()==17);
        require(load_section(root,"progression.character[nautilus_rabbit].attributes.max_health").as<int>()==20);
        require(load_section(root,"progression.character[shell_guardian].attributes.defense").as<int>()==3);
        require(load_section(root,"progression.character[shell_guardian].attributes.max_health").as<int>()==80);
        require(load_documents(root).rules.at("progression").is(candidate.rules.at("progression")));
    }
    ConfigScope scope(root,original);
    require(load_section(root,"progression.character[nautilus_beast].attributes.max_health").as<int>()==12);
    candidate.update("definitions.types[1].weight","99");
    require(candidate.rules.at("world")["types"][0]["weight"].as<int>()==99);
    candidate.update("definitions.equipment[equipment.nautilus_tool].modifiers[0].attribute","attack");
    rejects([&]{candidate.update("definitions.monsters[nautilus_beast].bad","1");});
    rejects([&]{candidate.update("definitions.monsters[nautilus_beast].id","another_id");});
    rejects([&]{candidate.update("definitions.monsters","[]");});
    rejects([&]{candidate.update("definitions.spawns[frontier].actors","[{definition_id: nautilus_raider, gear: [unknown]}]");});
    require(candidate.sources.at("config/definitions/spawns/spawns.yaml")["definitions"][0]["actors"].size()>1);
    rejects([&]{candidate.update("progression.character[nautilus_beast].attributes.attack","1");});
    rejects([&]{candidate.reload(root,"config/definitions/../world.yaml");});
}
}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    try{inheritance();updates(argv[1]);}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
