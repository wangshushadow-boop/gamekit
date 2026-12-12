#include "nautilus/ecs/systems/combat_geometry.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <limits>
namespace nautilus {
namespace {
double length(Vec3 p)noexcept{return std::sqrt(dot(p,p));}
Vec3 at(Segment s,double t)noexcept{return add(s.a,scale(sub(s.b,s.a),t));}
double clamp(double t)noexcept{return std::clamp(t,0.,1.);}
bool finite(Vec3 p)noexcept{return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
void check(bool ok){if(!ok)throw std::runtime_error("战斗几何字段、尺寸或范围无效，请核对相应字段说明");}
double number(const YAML::Node& v,double lo,double hi){const auto n=v.as<double>();check(std::isfinite(n)&&n>=lo&&n<=hi);return n;}
Vec3 vector(const YAML::Node& n,double lo,double hi){check(n.IsSequence()&&n.size()==3);return {number(n[0],lo,hi),number(n[1],lo,hi),number(n[2],lo,hi)};}
}
Vec3 socket_point(const SocketFrame& f,Vec3 p)noexcept{return add(f.origin,add(scale(f.x,p.x),add(scale(f.y,p.y),scale(f.z,p.z))));}
bool valid_socket(const SocketFrame& f)noexcept{
    if(!finite(f.origin)||!finite(f.x)||!finite(f.y)||!finite(f.z))return false;
    const double a=length(f.x),b=length(f.y),c=length(f.z);
    return a>.001&&b>.001&&c>.001&&a<10&&b<10&&c<10&&
        std::abs(dot(f.x,f.y))<.001*a*b&&std::abs(dot(f.x,f.z))<.001*a*c&&std::abs(dot(f.y,f.z))<.001*b*c;
}
Capsule body_capsule(Vec3 ground,Vec3 up,double h,BodyProfile p)noexcept{
    return {{add(ground,scale(up,h+p.radius)),add(ground,scale(up,h+p.height-p.radius))},p.radius};
}
std::optional<Vec3> segment_capsule(Segment path,Capsule cap,double padding)noexcept{
    // 标准有限线段最近点，处理零长度刃与退化球形受击体。
    const auto d1=sub(path.b,path.a),d2=sub(cap.axis.b,cap.axis.a),r=sub(path.a,cap.axis.a);
    const double a=dot(d1,d1),e=dot(d2,d2),f=dot(d2,r);
    double s=0,t=0;
    constexpr double eps=1e-12;
    if(a<=eps&&e<=eps){}
    else if(a<=eps)t=clamp(f/e);
    else{
        const double c=dot(d1,r);
        if(e<=eps)s=clamp(-c/a);
        else{
            const double b=dot(d1,d2),denom=a*e-b*b;
            if(denom>eps)s=clamp((b*f-c*e)/denom);
            t=(b*s+f)/e;
            if(t<0){t=0;s=clamp(-c/a);}
            else if(t>1){t=1;s=clamp((b-c)/a);}
        }
    }
    const auto p=at(path,s),q=at(cap.axis,t);
    const auto v=sub(p,q);const double radius=cap.radius+padding;
    if(dot(v,v)<=radius*radius+1e-12)return p;
    return {};
}
std::optional<double> ray_capsule(Segment path,Capsule cap)noexcept{
    // 有限线段与胶囊的首次接触；先求侧面，再求两端球，避免离散采样穿透。
    const auto d=sub(path.b,path.a),ba=sub(cap.axis.b,cap.axis.a),oa=sub(path.a,cap.axis.a);
    if(segment_capsule({path.a,path.a},cap))return 0.;
    const double dd=dot(d,d),bb=dot(ba,ba),r2=cap.radius*cap.radius;
    if(dd<=1e-15)return {};
    double best=std::numeric_limits<double>::infinity();
    const auto sphere=[&](Vec3 center){
        const auto oc=sub(path.a,center);const double b=dot(d,oc),c=dot(oc,oc)-r2,disc=b*b-dd*c;
        if(disc>=0){const double t=(-b-std::sqrt(disc))/dd;if(t>=0&&t<=1)best=std::min(best,t);}
    };
    if(bb>1e-12){
        const double bd=dot(ba,d),bo=dot(ba,oa),a=bb*dd-bd*bd,b=bb*dot(d,oa)-bo*bd,c=bb*dot(oa,oa)-bo*bo-r2*bb;
        const double disc=b*b-a*c;
        if(a>1e-12&&disc>=0){const double t=(-b-std::sqrt(disc))/a,y=bo+t*bd;if(t>=0&&t<=1&&y>=0&&y<=bb)best=t;}
    }
    sphere(cap.axis.a);sphere(cap.axis.b);
    return std::isfinite(best)?std::optional<double>(best):std::nullopt;
}
std::optional<double> segment_box(Segment path,const SocketFrame& f,const ShieldProfile& p,double padding)noexcept{
    if(!valid_socket(f))return {};
    const auto origin=socket_point(f,p.center);
    const auto a=sub(path.a,origin),d=sub(path.b,path.a);
    const Vec3 axes[]{f.x,f.y,f.z};const double half[]{p.half.x,p.half.y,p.half.z};
    double enter=0,leave=1;
    for(int i=0;i<3;++i){
        const double len=length(axes[i]);const auto axis=scale(axes[i],1/len);
        const double u=dot(a,axis),v=dot(d,axis),extent=half[i]*len+padding;
        if(std::abs(v)<1e-12){if(std::abs(u)>extent)return {};continue;}
        const double x=(-extent-u)/v,y=(extent-u)/v;
        enter=std::max(enter,std::min(x,y));leave=std::min(leave,std::max(x,y));
        if(enter>leave)return {};
    }
    return enter;
}
double phase_at(double elapsed,double windup,double duration,double contact)noexcept{
    if(elapsed<=windup)return contact*clamp(elapsed/std::max(windup,.001));
    return std::lerp(contact,1.,clamp((elapsed-windup)/std::max(duration-windup,.001)));
}
double attack_pose_phase(const nautilus_attack_state& state,bool projectile,double contact) noexcept {
    if(state.stage==NAUTILUS_ATTACK_PREPARE||state.stage==NAUTILUS_ATTACK_CHARGE)
        return projectile?state.attack_charge_phase:contact*state.attack_prepare_fraction;
    if(state.stage>=NAUTILUS_ATTACK_WINDUP&&state.stage<=NAUTILUS_ATTACK_RECOVERY)
        return projectile?clamp((state.elapsed_s-state.windup_s)/std::max(.001,state.duration_s-state.windup_s)):
            phase_at(state.elapsed_s,state.windup_s,state.duration_s,contact);
    return -1.;
}
CombatGeometry CombatGeometry::load(const std::filesystem::path& root){
    return parse(YAML::LoadFile((root/"templates/combat/geometry.yaml").string()));
}
CombatGeometry CombatGeometry::parse(const YAML::Node& n){
    check(n.IsMap()&&n.size()==8&&n["schema_version"].as<int>()==1);
    CombatGeometry g;
    g.substeps=static_cast<unsigned>(number(n["sweep_substeps"],1,8));check(n["sweep_substeps"].as<unsigned>()==g.substeps);
    const auto charge=n["charge"];check(charge.IsMap()&&charge.size()==3);
    g.charge_radius=number(charge["radius"],.001,2);g.charge_height=number(charge["height"],0,5);g.guard_height=number(charge["guard_height"],0,5);
    const auto bodies=n["bodies"];check(bodies.IsMap()&&bodies.size()==3);
    const char* names[]{"human","rabbit","beast"};
    for(size_t i=0;i<3;++i){auto b=bodies[names[i]];check(b.IsMap()&&b.size()==2);g.bodies_[i]={number(b["radius"],.01,5),number(b["height"],.02,10)};check(g.bodies_[i].height>=2*g.bodies_[i].radius);}
    const auto phases=n["clip_contact_phases"];check(phases.IsMap());
    for(auto v:phases)check(g.phases_.emplace(v.first.as<std::string>(),number(v.second,0,1)).second);
    const auto blades=n["blades"];check(blades.IsMap());
    for(auto v:blades){auto b=v.second;check(b.IsMap()&&b.size()==3);BladeProfile p{{vector(b["a"],-10,10),vector(b["b"],-10,10)},number(b["radius"],.001,2)};
        check(length(sub(p.local.a,p.local.b))>.001&&g.blades_.emplace(v.first.as<std::string>(),p).second);}
    const auto shields=n["shields"];check(shields.IsMap());
    for(auto v:shields){auto b=v.second;check(b.IsMap()&&b.size()==3);ShieldProfile p{vector(b["center"],-10,10),vector(b["half"],.001,5),number(b["phase"],0,1)};
        check(g.shields_.emplace(v.first.as<std::string>(),p).second);}
    const auto projectiles=n["projectiles"];check(projectiles.IsMap());
    for(auto v:projectiles)check(g.projectile_origins_.emplace(v.first.as<std::string>(),vector(v.second,-5,5)).second);
    return g;
}
const BladeProfile* CombatGeometry::blade(std::string_view id)const noexcept{auto i=blades_.find(id);return i==blades_.end()?nullptr:&i->second;}
double CombatGeometry::lateral_extent(bool include_shields)const noexcept{
    double extent=0;
    for(auto body:bodies_)extent=std::max(extent,body.radius);
    // 挂点相对角色原点偏移和各变换轴长度均不超过 10 米/倍。
    if(include_shields)for(const auto& [name,s]:shields_){
        const auto reach=std::abs(s.center.x)+std::abs(s.center.y)+std::abs(s.center.z)+s.half.x+s.half.y+s.half.z;
        extent=std::max(extent,10.+10.*reach);
    }
    return extent;
}
const ShieldProfile* CombatGeometry::shield(std::string_view id)const noexcept{auto i=shields_.find(id);return i==shields_.end()?nullptr:&i->second;}
const Vec3* CombatGeometry::projectile_origin(std::string_view id)const noexcept{auto i=projectile_origins_.find(id);return i==projectile_origins_.end()?nullptr:&i->second;}
double CombatGeometry::contact_phase(std::string_view id)const noexcept{auto i=phases_.find(id);return i==phases_.end()?.48:i->second;}
}
