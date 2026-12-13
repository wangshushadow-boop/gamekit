#pragma once
#include "wire.hpp"
#include <flatbuffers/flexbuffers.h>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <cstring>
#include <zlib.h>

class NautilusWire : public godot::RefCounted {
    GDCLASS(NautilusWire, godot::RefCounted)
    using Bytes=godot::PackedByteArray;
    using Dict=godot::Dictionary;
    using Array=godot::Array;
    using String=godot::String;
    std::vector<uint8_t> parts;
    size_t expected=0;
    static Bytes copy(const flatbuffers::FlatBufferBuilder& b){
        Bytes out;out.resize(b.GetSize());std::memcpy(out.ptrw(),b.GetBufferPointer(),b.GetSize());return out;
    }
    static godot::Variant value(flexbuffers::Reference r){
        if(r.IsMap()){
            Dict result;const auto map=r.AsMap();const auto keys=map.Keys();
            for(size_t i=0;i<map.size();++i)result[String::utf8(keys[i].AsKey())]=value(map.Values()[i]);
            return result;
        }
        if(r.IsVector()){
            Array result;const auto vec=r.AsVector();result.resize(vec.size());
            for(size_t i=0;i<vec.size();++i)result[i]=value(vec[i]);
            return result;
        }
        if(r.IsString())return String::utf8(r.AsString().c_str(),r.AsString().length());
        if(r.IsBool())return r.AsBool();
        if(r.IsIntOrUint())return r.AsInt64();
        if(r.IsFloat())return r.AsDouble();
        return {};
    }
    static Dict invalid(){Dict d;d["error"]=true;return d;}
    Dict decode_packet(std::span<const uint8_t> bytes,bool allow_fragment){
        using namespace nautilus::net;
        const auto* p=read(bytes);if(!p)return invalid();
        if(auto part=p->body_as_Fragment()){
            const auto n=part->bytes()->size();
            if(!allow_fragment||!n||part->total()>max_packet||part->offset()!=parts.size()||
               part->offset()+n>part->total()||(expected&&expected!=part->total()))return invalid();
            expected=part->total();parts.insert(parts.end(),part->bytes()->begin(),part->bytes()->end());
            if(parts.size()!=expected)return {};
            auto assembled=std::move(parts);parts.clear();expected=0;return decode_packet(assembled,false);
        }
        if(auto frame=p->body_as_WorldFrame()){
            auto data=frame->state();
            uLongf size=frame->uncompressed_size();
            if(!size||size>max_packet)return invalid();
            std::vector<uint8_t> raw(size);
            if(uncompress(raw.data(),&size,data->data(),data->size())!=Z_OK||size!=raw.size())return invalid();
            if(!flexbuffers::VerifyBuffer(raw.data(),raw.size()))return invalid();
            auto root=flexbuffers::GetRoot(raw);
            return root.IsMap()?Dict(value(root)):invalid();
        }
        if(auto m=p->body_as_Motion()){
            auto vec=[](auto v){return Array::make(v->x(),v->y(),v->z());};
            Dict d;d["universe_id"]=int64_t(m->scope()->universe());d["instance_id"]=int64_t(m->scope()->instance());
            d["epoch"]=int64_t(m->scope()->epoch());d["tick"]=int64_t(m->tick());
            d["motion"]=Array::make(int64_t(m->actor()),vec(m->position()),vec(m->facing()),vec(m->foot()),
                m->height(),int64_t(m->movement_ack()),int64_t(m->reliable_ack()));return d;
        }
        return invalid();
    }
protected:
    static void _bind_methods(){
        godot::ClassDB::bind_method(godot::D_METHOD("acknowledge","tick"),&NautilusWire::acknowledge);
        godot::ClassDB::bind_method(godot::D_METHOD("login","ticket","credential"),&NautilusWire::login);
        godot::ClassDB::bind_method(godot::D_METHOD("command","state","sequence","kind","args","asset_serial"),&NautilusWire::command);
        godot::ClassDB::bind_method(godot::D_METHOD("decode","bytes"),&NautilusWire::decode);
    }
public:
    Bytes acknowledge(int64_t tick){
        using namespace nautilus::net;
        flatbuffers::FlatBufferBuilder b;
        finish(b,Payload::FrameAck,CreateFrameAck(b,tick).Union());
        return copy(b);
    }
    Bytes login(const String& ticket,const String& credential){
        using namespace nautilus::net;flatbuffers::FlatBufferBuilder b;
        finish(b,Payload::Login,CreateLogin(b,b.CreateString(ticket.utf8().get_data()),b.CreateString(credential.utf8().get_data())).Union());return copy(b);
    }
    Bytes command(const Dict& state,int64_t seq,const String& kind,const Array& args,int64_t asset){
        using namespace nautilus::net;const auto op=operation(kind.utf8().get_data());
        if(op==Operation::Invalid)return {};
        Scope scope{uint64_t(state["universe_id"]),uint64_t(state["instance_id"]),uint64_t(state["epoch"])};
        std::vector<double> axes;std::vector<int64_t> integers;
        flatbuffers::FlatBufferBuilder b;
        // 移动与瞄准直接使用传给原生预测的两个向量，禁止格式化为小数字符串后再解析。
        if(op==Operation::I||op==Operation::A){
            if(args.size()!=(op==Operation::I?5:2))return {};
            for(int i=0;i<2;++i){
                if(args[i].get_type()!=godot::Variant::VECTOR3)return {};
                const godot::Vector3 v=args[i];
                if(!v.is_finite())return {};
                axes.insert(axes.end(),{v.x,v.y,v.z});
            }
            for(int i=2;i<args.size();++i)integers.push_back(int64_t(args[i]));
        }else{
            for(int i=0;i<args.size();++i)integers.push_back(String(args[i]).to_int());
        }
        finish(b,Payload::Command,CreateCommand(b,&scope,seq,op,asset,b.CreateVector(axes),b.CreateVector(integers)).Union());return copy(b);
    }
    Dict decode(const Bytes& bytes){return decode_packet({bytes.ptr(),size_t(bytes.size())},true);}
};
