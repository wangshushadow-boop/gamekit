#pragma once
#include "interest.hpp"
#include "nautilus/game_host.hpp"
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
        "combat_feedback.yaml","render_performance.yaml","gear_visual.yaml","templates/presentation.yaml"};
    std::map<std::string,std::pair<uint64_t,std::string>> changes_;
public:
    uint64_t revision=1;
    InterestRules interest;
    LiveRules(GameHost& world,const std::filesystem::path& data,const std::filesystem::path& active)
        :world_(world),interest(load_interest_rules(data/"templates/network_interest.yaml")){
        for(const auto& entry:std::filesystem::recursive_directory_iterator(data)){
            if(!entry.is_regular_file()||entry.path().extension()!=".yaml")continue;
            const auto name=entry.path().lexically_relative(data).generic_string();
            const auto target=staging_.path/name;
            std::filesystem::create_directories(target.parent_path());
            std::filesystem::copy_file(entry.path(),target);
            if(name=="world.yaml"||name=="combat.yaml"||name.starts_with("templates/"))native_.insert(name);
        }
        // 存档可能带有与客户端随包模板不同的基线。
        for(const auto& name:native_){
            if(name=="templates/presentation.yaml")continue;
            if(name=="world.yaml")std::filesystem::copy_file(active,staging_.path/name,std::filesystem::copy_options::overwrite_existing);
            std::ifstream in(staging_.path/name,std::ios::binary);
            std::string raw{std::istreambuf_iterator<char>(in),{}};
            changes_[name]={1,hex_text(raw)};
        }
    }
    const std::filesystem::path& data_root()const { return staging_.path; }
    std::string updates(uint64_t since)const{
        std::ostringstream out;
        out<<'{';
        bool first=true;
        for(const auto& [name,item]:changes_)if(item.first>since){
            if(!first)out<<',';
            first=false;
            out<<std::quoted(name)<<':'<<std::quoted(item.second);
        }
        out<<'}';
        return out.str();
    }
    void apply(std::istream& fields){
        std::string name,hex;
        if(!(fields>>name>>hex)||!(fields>>std::ws).eof()||(!native_.contains(name)&&!presentation_.contains(name))||
            hex.size()%2||hex.size()>196608)throw std::runtime_error("无效的配置文件请求");
        std::string raw;
        auto digit=[](char c)->int{
            if(c>='0'&&c<='9')return c-'0';
            if(c>='a'&&c<='f')return c-'a'+10;
            throw std::runtime_error("配置编码无效");
        };
        for(size_t i=0;i<hex.size();i+=2)raw+=char(digit(hex[i])*16+digit(hex[i+1]));
        if(raw.find('\0')!=std::string::npos)throw std::runtime_error("配置含无效字符");
        if(presentation_.contains(name)){
            if(YAML::LoadAll(raw).size()!=1)throw std::runtime_error("需要一份表现配置文档");
        }else{
            const auto target=staging_.path/name;
            const auto backup=target.string()+".previous";
            std::filesystem::rename(target,backup);
            try{
                std::ofstream out(target,std::ios::binary);
                out<<raw;out.close();
                if(!out)throw std::runtime_error("无法暂存配置");
                if(name=="templates/network_interest.yaml")interest=load_interest_rules(target);
                else world_.apply_rules(staging_.path,name,false);
            }catch(...){std::filesystem::rename(backup,target);throw;}
            std::filesystem::remove(backup);
        }
        changes_[name]={++revision,std::move(hex)};
    }
};
}
