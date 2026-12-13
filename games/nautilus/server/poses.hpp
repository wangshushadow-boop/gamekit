#pragma once
#include "nautilus/nautilus_api.h"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <tuple>
#include <stdexcept>

namespace nautilus::lan {
// 启动时读取 Godot 导出的局部挂点，运行时不加载引擎，也不接受客户端姿态。
class Poses {
    using Key=std::tuple<uint32_t,uint32_t,std::string>;
    std::map<Key,std::array<SocketFrame,65>> tracks;
    static Vec3 unit(Vec3 v){return scale(v,1/std::sqrt(dot(v,v)));}
    static Vec3 cross3(Vec3 a,Vec3 b){
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
public:
    explicit Poses(const char* path){
        std::ifstream in(path);
        unsigned n;std::string version;
        if(!(in>>version>>n)||version!="POSE1"||!n||n>4096)
            throw std::runtime_error("缺少有效轨迹，请先运行 tools/bake.gd");
        for(unsigned i=0;i<n;++i){
            uint32_t gear,socket;std::string clip;
            if(!(in>>gear>>socket>>clip)||socket>2||clip.size()>47)
                throw std::runtime_error("轨迹索引非法");
            auto [it,added]=tracks.try_emplace(Key{gear,socket,clip});
            if(!added)throw std::runtime_error("重复轨迹");
            for(auto& f:it->second){
                for(auto* v:{&f.origin,&f.x,&f.y,&f.z})in>>v->x>>v->y>>v->z;
                if(!in||!valid_socket(f)||dot(f.origin,f.origin)>36)
                    throw std::runtime_error("非法挂点 "+clip);
            }
        }
        if(in>>version)throw std::runtime_error("轨迹尾部非法");
    }
    static int32_t sample(void* user,const nautilus_pose_sample_request* q,nautilus_socket_frame* out){
        const auto& tracks=static_cast<Poses*>(user)->tracks;
        const auto it=tracks.find({q->gear,q->socket,q->animation});
        if(it==tracks.end()||!std::isfinite(q->phase))return -1;
        const auto& f=it->second[std::lround(std::clamp(q->phase,0.,1.)*64)];
        const auto up=unit(q->origin),right=unit(cross3(q->forward,up)),back=cross3(right,up);
        // 以胸口为支点近似还原脊柱转向。近战扫掠仍由原执行器连接相邻采样。
        const auto d=q->action_direction;
        double yaw=0,pitch=0;
        if(dot(d,d)>1e-8){
            yaw=std::clamp(std::atan2(-dot(d,right),-dot(d,back)),-1.0472,1.0472);
            pitch=std::clamp(std::asin(std::clamp(dot(unit(d),up),-1.,1.)),-1.2566,1.2566);
        }
        const auto rotate=[&](Vec3 v){
            double y=v.y*std::cos(pitch)-v.z*std::sin(pitch);
            double z=v.y*std::sin(pitch)+v.z*std::cos(pitch);
            return add(scale(up,y),add(scale(right,v.x*std::cos(yaw)+z*std::sin(yaw)),
                                        scale(back,z*std::cos(yaw)-v.x*std::sin(yaw))));
        };
        auto offset=f.origin;offset.y-=1.;
        *out={add(q->origin,add(up,rotate(offset))),rotate(f.x),rotate(f.y),rotate(f.z)};
        return 0;
    }
};
}
