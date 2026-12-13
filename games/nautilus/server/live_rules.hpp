#pragma once
#include "interest.hpp"
#include "nautilus/game_host.hpp"
#include "nautilus/rules/home_catalog.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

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
    const std::set<std::string> presentation_{"input_behavior.yaml","input_defaults.yaml","movement_visual.yaml",
        "combat_feedback.yaml","render_performance.yaml","config/presentation.yaml"};
    std::map<std::string,std::pair<uint64_t,std::string>> changes_;
public:
    uint64_t revision=1;
    InterestRules interest;
    LiveRules(GameHost& world,const std::filesystem::path& data,const std::filesystem::path& active)
        :world_(world),interest(load_interest_rules(data)){
        for(const auto& entry:std::filesystem::recursive_directory_iterator(data/"config")){
            if(!entry.is_regular_file()||entry.path().extension()!=".yaml")continue;
            const auto name=entry.path().lexically_relative(data).generic_string();
            // 客户端配置不参与原生规则加载或初始同步。
            if(name=="config/input.yaml"||name=="config/presentation.yaml")continue;
            config_category(name);
            const auto target=staging_.path/name;
            std::filesystem::create_directories(target.parent_path());
            std::filesystem::copy_file(entry.path(),target);
            native_.insert(name);
        }
        // 存档可能带有与客户端随包模板不同的基线。
        for(const auto& name:native_){
            if(name==world_config_path)std::filesystem::copy_file(active,staging_.path/name,std::filesystem::copy_options::overwrite_existing);
            std::ifstream in(staging_.path/name,std::ios::binary);
            std::string raw{std::istreambuf_iterator<char>(in),{}};
            changes_[name]={1,hex_text(raw)};
        }
    }
    const std::filesystem::path& data_root()const { return staging_.path; }
    template<class F> void updates(uint64_t since,F write)const{
        for(const auto& [name,item]:changes_)if(item.first>since)write(name,item.second);
    }
    void apply(const std::string& request,std::string hex){
        const auto separator=request.find('#');
        const auto name=request.substr(0,separator);
        if((!native_.contains(name)&&!presentation_.contains(name))||
            hex.size()%2||hex.size()>196608)throw std::runtime_error("无效的配置文件请求");
        std::string raw;
        auto digit=[](char c)->int{
            if(c>='0'&&c<='9')return c-'0';
            if(c>='a'&&c<='f')return c-'a'+10;
            throw std::runtime_error("配置编码无效");
        };
        for(size_t i=0;i<hex.size();i+=2)raw+=char(digit(hex[i])*16+digit(hex[i+1]));
        if(raw.find('\0')!=std::string::npos)throw std::runtime_error("配置含无效字符");
        // 单个普通标量只需上传节点和值，使用原始字节位置替换，注释、顺序和其他字段不变。
        if(separator!=std::string::npos){
            if(!native_.contains(name)||raw.empty()||raw.find_first_of("\r\n#")!=std::string::npos)
                throw std::runtime_error("只允许更新业务配置标量");
            std::ifstream in(staging_.path/name,std::ios::binary);
            std::string source{std::istreambuf_iterator<char>(in),{}};
            const auto field=request.substr(separator+1);
            const auto previous=section(YAML::Load(source),field);
            const auto value=YAML::LoadAll(raw);
            if(!previous.IsScalar()||previous.Tag()!="?"||value.size()!=1||!value[0].IsScalar()||
               value[0].Scalar()!=raw||value[0].Tag()!="?")throw std::runtime_error("配置标量格式无效");
            const auto start=static_cast<size_t>(previous.Mark().pos);
            if(source.compare(start,previous.Scalar().size(),previous.Scalar())!=0)
                throw std::runtime_error("无法定位标量原文");
            source.replace(start,previous.Scalar().size(),raw);
            if(!section(YAML::Load(source),field).IsScalar())throw std::runtime_error("标量类型无效");
            raw=std::move(source);
            hex=hex_text(raw);
        }
        if(presentation_.contains(name)){
            const auto docs=YAML::LoadAll(raw);
            if(docs.size()!=1)throw std::runtime_error("需要一份表现配置文档");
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
                world_.apply_rules(staging_.path,name,false);
                interest=proposed;
            }catch(...){std::filesystem::rename(backup,target);throw;}
            std::filesystem::remove(backup);
        }
        changes_[name]={++revision,std::move(hex)};
    }
};
}
