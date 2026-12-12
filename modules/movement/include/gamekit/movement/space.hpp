#pragma once
#include "gamekit/common/math.hpp"
#include <stdexcept>
namespace gamekit::movement {
using math::Vec3;
using math::Pose;
// position 是场景局部坐标；frame.origin 是同一场景中米制的物理点。
// up 是物体/身体局部参考轴，不要求指向星球中心。
struct SpatialFrame {Vec3 origin{},up{0,1,0};};
struct SpatialRelation {
    double path_m=0,range_m=0; // 可行进路径度量、命中距离
    double transverse_m=0; // 场景定义的垂直于接敌方向的间隔
    Vec3 direction{};
};
// 场景装配一次几何策略。共享动作/运动仲裁只使用米、秒与方向，
// 不从 position 推断球面法线、半径或地面高度。
class ActorSpatialRules {
public:
    struct Operations {
        double (*distance)(const void*,Vec3,Vec3)noexcept;
        Vec3 (*direction)(const void*,Vec3,Vec3)noexcept;
        Vec3 (*project)(const void*,Pose,Vec3)noexcept;
        void (*rotate)(const void*,Pose&,double)noexcept;
        Vec3 (*transport)(const void*,Vec3,Vec3,Vec3)noexcept;
        double (*progress)(const void*,Vec3,Vec3,Vec3)noexcept;
        SpatialRelation (*relative)(const void*,Pose,SpatialFrame,Vec3,SpatialFrame)noexcept;
        double (*approach)(const void*,const SpatialRelation&,double)noexcept;
        void (*face)(const void*,Pose&,Vec3,double)noexcept;
        Vec3 (*blend)(const void*,Pose,Vec3,Vec3,double)noexcept;
    };
    constexpr ActorSpatialRules(const void* context,const Operations& ops):context_(context),ops_(ops){
        if(!ops.distance||!ops.direction||!ops.project||!ops.rotate||!ops.transport||
           !ops.progress||!ops.relative||!ops.approach||!ops.face||!ops.blend)
            throw std::invalid_argument("缺少运动空间运算");
    }
    double distance(Vec3 a,Vec3 b)const noexcept{return ops_.distance(context_,a,b);}
    Vec3 direction(Vec3 a,Vec3 b)const noexcept{return ops_.direction(context_,a,b);}
    Vec3 project(Pose a,Vec3 d)const noexcept{return ops_.project(context_,a,d);}
    void rotate(Pose& a,double radians)const noexcept{ops_.rotate(context_,a,radians);}
    Vec3 transport(Vec3 a,Vec3 b,Vec3 d)const noexcept{return ops_.transport(context_,a,b,d);}
    double progress(Vec3 a,Vec3 b,Vec3 d)const noexcept{return ops_.progress(context_,a,b,d);}
    SpatialRelation relative(Pose a,SpatialFrame frame,Vec3 b,SpatialFrame target)const noexcept{
        return ops_.relative(context_,a,frame,b,target);
    }
    double approach_gap(const SpatialRelation& relation,double stop)const noexcept{return ops_.approach(context_,relation,stop);}
    void face(Pose& a,Vec3 d,double max_radians)const noexcept{ops_.face(context_,a,d,max_radians);}
    Vec3 blend(Pose a,Vec3 from,Vec3 to,double fraction)const noexcept{return ops_.blend(context_,a,from,to,fraction);}
private:
    const void* context_;
    Operations ops_;
};
}
