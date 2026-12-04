#pragma once
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <yaml-cpp/yaml.h>
#include <string>
#include <stdexcept>

namespace tuning_yaml {
// YAML 标记使用 UTF-8 字节偏移。只替换标量原文，保留注释、引号和布局。
inline void fields(const YAML::Node& node,const std::string& path,const std::string& key,
                   const std::string& text,godot::Array& rows){
    if(node.IsMap()){
        for(const auto& item:node){
            const auto name=item.first.as<std::string>();
            fields(item.second,path.empty()?name:path+"."+name,name,text,rows);
        }
        return;
    }
    const bool inline_list=node.IsSequence()&&node.Style()==YAML::EmitterStyle::Flow;
    if(node.IsSequence()&&!inline_list){
        for(size_t i=0;i<node.size();++i)
            fields(node[i],path+"["+std::to_string(i)+"]",key,text,rows);
        return;
    }
    if(!node.IsScalar()&&!node.IsNull()&&!inline_list)return;
    const auto mark=node.Mark();
    const size_t begin=static_cast<size_t>(mark.pos);
    if(begin>=text.size())return;
    size_t end=begin;
    const char quote=text[begin];
    if(node.IsNull()){
        // 显式 null 也列在配置面板；映射中的空白值没有可替换的文本范围。
        if(text.compare(begin,4,"null")==0)end=begin+4;
        else if(text[begin]=='~')end=begin+1;
        else return;
    }else if(inline_list){
        int depth=0;
        char delimiter=0;
        do{
            const char ch=text[end++];
            if(delimiter){
                if(delimiter=='"'&&ch=='\\'&&end<text.size())++end;
                else if(ch==delimiter)delimiter=0;
            }else if(ch=='"'||ch=='\'')delimiter=ch;
            else if(ch=='[')++depth;
            else if(ch==']')--depth;
        }while(depth>0&&end<text.size());
        if(text.find('\n',begin)<end){
            for(size_t i=0;i<node.size();++i)
                fields(node[i],path+"["+std::to_string(i)+"]",key,text,rows);
            return;
        }
    }else if(quote=='"'||quote=='\''){
        for(end=begin+1;end<text.size();){
            const char ch=text[end++];
            if(quote=='"'&&ch=='\\'&&end<text.size()){++end;continue;}
            if(ch==quote){
                if(quote=='\''&&end<text.size()&&text[end]==quote){++end;continue;}
                break;
            }
        }
    }else{
        end=begin+node.Scalar().size();
        if(text.compare(begin,node.Scalar().size(),node.Scalar())!=0)return;
    }
    godot::Dictionary row;
    row["key"]=godot::String::utf8(key.c_str());
    row["path"]=godot::String::utf8(path.c_str());
    row["start"]=int64_t(begin);
    row["end"]=int64_t(end);
    row["line"]=mark.line;
    row["value"]=godot::String::utf8(text.data()+begin,end-begin);
    rows.append(row);
}
inline godot::Dictionary inspect(const godot::String& source){
    godot::Dictionary result;
    try{
        const std::string text=source.utf8().get_data();
        const auto docs=YAML::LoadAll(text);
        if(docs.size()!=1)throw std::runtime_error("需要一个 YAML 文档");
        godot::Array rows;
        fields(docs.front(),"","",text,rows);
        result["rows"]=rows;
    }catch(const std::exception& e){result["error"]=godot::String::utf8(e.what());}
    return result;
}
}
