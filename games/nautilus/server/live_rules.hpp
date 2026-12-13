#pragma once
#include "interest.hpp"
#include "nautilus/game_host.hpp"
#include "nautilus/rules/home_catalog.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>

namespace nautilus::lan {
inline std::string hex_text(std::string_view text){
    constexpr char digits[]="0123456789abcdef";
    std::string out;
    out.reserve(text.size()*2);
    for(unsigned char c:text){out+=digits[c>>4];out+=digits[c&15];}
    return out;
}

// 所有文件共用同一份会话目录，原生加载器从中解析跨文件引用。
class LiveRules {
    struct Directory {
        std::filesystem::path path;
        Directory(){
            std::string pattern=(std::filesystem::temp_directory_path()/"nautilus-rules-XXXXXX").string();
            if(!mkdtemp(pattern.data()))throw std::runtime_error("无法创建调参目录");
            path=pattern;
        }
        ~Directory(){std::error_code ec;std::filesystem::remove_all(path,ec);}
    } staging_;
    GameHost& world_;
    std::set<std::string> native_;
    std::map<std::string,std::pair<uint64_t,std::string>> changes_;
public:
    uint64_t revision=1;
    InterestRules interest;
    LiveRules(GameHost& world,const std::filesystem::path& data,const std::filesystem::path& active)
        :world_(world),interest(load_interest_rules(data)){
        size_t total=0;
        auto baseline=[&](const std::string& name,const std::filesystem::path& path){
            std::ifstream in(path,std::ios::binary);
            if(!in)throw std::runtime_error("无法读取配置："+name);
            std::string raw{std::istreambuf_iterator<char>(in),{}};
            total+=raw.size();
            if(raw.empty()||raw.size()>96*1024||total>320*1024||changes_.contains(name))
                throw std::runtime_error("配置为空、超出快照预算或名称重复："+name);
            changes_[name]={1,hex_text(raw)};
        };
        // 只分发根工程装配的客户端配置，不解析引擎私有字段。
        for(const auto& entry:std::filesystem::recursive_directory_iterator(data/"client")){
            if(!entry.is_regular_file()||entry.path().extension()!=".yaml")continue;
            baseline(entry.path().lexically_relative(data/"client").generic_string(),entry.path());
        }
        baseline("config/input.yaml",data/"config/input.yaml");
        baseline("config/presentation.yaml",data/"config/presentation.yaml");
        for(const auto& entry:std::filesystem::recursive_directory_iterator(data/"config")){
            if(!entry.is_regular_file()||entry.path().extension()!=".yaml")continue;
            const auto name=entry.path().lexically_relative(data).generic_string();
            // 表现配置单独同步，不参与原生规则加载。
            if(name=="config/input.yaml"||name=="config/presentation.yaml")continue;
            config_category(name);
            const auto target=staging_.path/name;
            std::filesystem::create_directories(target.parent_path());
            // 存档可能带有与客户端随包模板不同的基线。
            std::filesystem::copy_file(name==world_config_path?active:entry.path(),target);
            native_.insert(name);
            baseline(name,target);
        }
    }
    const std::filesystem::path& data_root()const { return staging_.path; }
    template<class F> void updates(uint64_t since,F write)const{
        for(const auto& [name,item]:changes_)if(item.first>since)write(name,item.second);
    }
    void apply(const std::string& name,const std::string& raw,bool validate_only=false){
        if(!changes_.contains(name)||raw.empty()||raw.size()>96*1024||raw.find('\0')!=std::string::npos)
            throw std::runtime_error("无效的配置文件请求");
        auto hex=hex_text(raw);
        // 给场景、玩家和动作快照预留空间，避免合法的单文件更新累积后无法发送首包。
        size_t total=hex.size();
        for(const auto& [key,entry]:changes_)if(key!=name)total+=entry.second.size();
        if(total>640*1024)throw std::runtime_error("配置总量超出联机快照预算");
        if(!native_.contains(name)){
            const auto docs=YAML::LoadAll(raw);
            if(docs.size()!=1||!docs[0].IsMap())throw std::runtime_error("需要一份表现配置文档");
            if(name=="config/presentation.yaml"){
                const auto& doc=docs.front();
                if(!doc.IsMap()||doc.size()!=4||doc["schema_version"].as<unsigned>()!=1||
                   !doc["assets"]["bindings"].IsMap()||!doc["assets"]["scene_assets"].IsMap()||
                   !doc["equipment"].IsSequence()||!doc["buildings"].IsMap())throw std::runtime_error("表现配置无效");
                const auto catalog=load_industry_config(staging_.path).construction;
                if(doc["buildings"].size()!=catalog.buildings.size())throw std::runtime_error("建筑外观与目录数量不符");
                for(const auto& building:catalog.buildings){
                    const auto visual=doc["buildings"][std::to_string(building.id)].as<std::string>();
                    if(visual!="bench"&&visual!="cabin"&&visual!="warehouse"&&visual!="farmland"&&visual!="furnace")
                        throw std::runtime_error("建筑外观预设无效："+visual);
                }
            }
        }else{
            const auto target=staging_.path/name;
            const auto backup=target.string()+".previous";
            std::filesystem::rename(target,backup);
            try{
                std::ofstream out(target,std::ios::binary);
                out<<raw;out.close();
                if(!out)throw std::runtime_error("无法暂存配置");
                // 网络预算和模拟调度共用 runtime.yaml，二者都通过检查后再发布。
                const auto proposed=name=="config/runtime.yaml"?load_interest_rules(staging_.path):interest;
                world_.apply_rules(staging_.path,name,validate_only);
                if(validate_only){
                    std::filesystem::rename(backup,target);
                    return;
                }
                interest=proposed;
            }catch(...){std::filesystem::rename(backup,target);throw;}
            std::filesystem::remove(backup);
        }
        if(!validate_only)changes_[name]={++revision,std::move(hex)};
    }
};
}
