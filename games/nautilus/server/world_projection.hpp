#pragma once
#include "interest.hpp"
#include <flatbuffers/flexbuffers.h>
#include <concepts>
#include <utility>
#include <type_traits>
#include <string_view>

// 快照的标量、对象和数组直接写入 FlexBuffers。64 位标量间接存放，
// 避免一个高精度数把整张地图的索引和向量元素都扩为八字节。
namespace nautilus::lan {
class Projection {
public:
    template<class T> void value(const T& x){
        if constexpr(std::same_as<T,bool>) buffer.Bool(x);
        else if constexpr(std::is_enum_v<T>) value(static_cast<std::underlying_type_t<T>>(x));
        else if constexpr(std::signed_integral<T>){
            if(std::in_range<int32_t>(x))buffer.Int(x);else buffer.IndirectInt(x);
        }else if constexpr(std::unsigned_integral<T>){
            if(std::in_range<uint32_t>(x))buffer.UInt(x);else buffer.IndirectUInt(x);
        }else if constexpr(std::floating_point<T>){
            if(x==0)buffer.Int(0);
            else if(static_cast<double>(static_cast<float>(x))==x)buffer.Float(static_cast<float>(x));
            else buffer.IndirectDouble(x);
        }else if constexpr(requires{x.x;x.y;x.z;})row(x.x,x.y,x.z);
        else{
            const std::string_view text(x);
            buffer.String(text.data(),text.size());
        }
    }
    template<class T> void field(const char* key,const T& x){buffer.Key(key);value(x);}
    template<class... T> void row(const T&... items){array([&]{(value(items),...);});}
    template<class F> void array(F write){
        const auto start=buffer.StartVector();write();buffer.EndVector(start,false,false);
    }
    template<class F> void array(const char* key,F write){buffer.Key(key);array(write);}
    template<class F> void map(F write){const auto start=buffer.StartMap();write();buffer.EndMap(start);}
    template<class F> void map(const char* key,F write){buffer.Key(key);map(write);}
    template<class Range,class F> void rows(const char* key,const Range& range,F write){
        array(key,[&]{for(const auto& item:range)write(item);});
    }
    template<class Range> void list(const char* key,const Range& range){
        rows(key,range,[&](const auto& item){value(item);});
    }
    const std::vector<uint8_t>& finish(){buffer.Finish();return buffer.GetBuffer();}
private:
    flexbuffers::Builder buffer;
};
}
