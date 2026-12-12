#include "gamekit/physics/world.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Physics/StateRecorderImpl.h>
#include <cmath>
#include <limits>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Character/Character.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <algorithm>
#include <map>
#include <optional>
#include <stdexcept>

namespace gamekit::physics {
namespace {
using namespace JPH;
struct Runtime {
    // 嵌入已完成 Jolt 初始化的宿主时借用类型注册表，不接管其生命周期。
    const bool owner=Factory::sInstance==nullptr;
    Runtime(){
        if(owner){RegisterDefaultAllocator();Factory::sInstance=new Factory;RegisterTypes();}
    }
    ~Runtime(){
        if(owner){UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;}
    }
};
Vec3 vec(Vector v){return {float(v.x),float(v.y),float(v.z)};}
Quat rotation(Vector up){return Quat::sFromTo(Vec3::sAxisY(),vec(up).Normalized());}
Quat orientation(Vector up,Vector forward){
    auto y=vec(up).Normalized(),x=y.Cross(vec(forward)).Normalized(),z=x.Cross(y);
    return Mat44(Vec4(x,0),Vec4(y,0),Vec4(z,0),Vec3::sZero()).GetQuaternion();
}
template<class V> Vector vector(const V& v){return {v.GetX(),v.GetY(),v.GetZ()};}

bool finite(double x){return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max();}
bool positive(double x){return finite(x)&&float(x)>0;}
bool finite(Vector v){return finite(v.x)&&finite(v.y)&&finite(v.z);}
bool unit(Vector v){return finite(v)&&std::abs(v.x*v.x+v.y*v.y+v.z*v.z-1)<1.e-4;}
void require(bool ok){if(!ok)throw std::invalid_argument("invalid physics input");}
bool box(Vector v){return positive(v.x)&&positive(v.y)&&positive(v.z);}
void validate_axes(Vector up,Vector forward){
    require(unit(up)&&unit(forward)&&vec(up).Cross(vec(forward)).LengthSq()>1.e-8f);
}
struct LayoutKey {};
struct Saved final:Snapshot {
    std::shared_ptr<const LayoutKey> layout;
    uint64_t revision=0;
    std::string state;
};
class JoltWorld final:public World {
public:
    explicit JoltWorld(const WorldConfig&);
    ~JoltWorld() override;
    std::unique_ptr<const Snapshot> capture()const override;
    bool restore(const Snapshot&) override;
    void add_mesh(std::span<const Vector> vertices,std::span<const Triangle> triangles) override;
    uint32_t add_cylinder(Vector base,Vector up,double radius,double height) override;
    void add_box(Vector center,Vector up,Vector half_extent) override;
    uint32_t add_rigid_box(Vector center,Vector up,Vector forward,Vector half_extent,Motion motion,double mass,double friction) override;
    uint32_t add_rigid_character(Vector center,Vector up,double radius,double height,double support_depth) override;
    void move_kinematic(uint32_t body,Vector center,Vector up,Vector forward,double dt) override;
    BodyState body_state(uint32_t body)const override;
    bool support(uint32_t character,Support& out)const override;
    void set_character_up(uint32_t character,Vector up) override;
    void set_velocity(uint32_t body,Vector velocity) override;
    bool touching(uint32_t a,uint32_t b)const override;
    void simulate(double dt,int substeps) override;
    void remove(uint32_t body) override;
    void optimize() override;
    CharacterStep move(Vector foot,Vector up,double radius,double height,Vector velocity,
                       double dt,bool walk_on_ground) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
struct JoltWorld::Impl {
    WorldConfig config;
    std::shared_ptr<const LayoutKey> layout=std::make_shared<LayoutKey>();
    uint64_t revision=0;
    uint32_t count=0;
    void check(uint32_t id)const{
        require(!(id&BodyID::cBroadPhaseBit)&&(id&BodyID::cMaxBodyIndex)<config.body_capacity&&
            system.GetBodyInterface().IsAdded(BodyID(id)));
    }

    ObjectLayerPairFilterTable pairs{1};
    BroadPhaseLayerInterfaceTable layers{1,1};
    std::optional<ObjectVsBroadPhaseLayerFilterTable> filter;
    TempAllocatorImpl scratch{4*1024*1024};
    PhysicsSystem system;
    JobSystemSingleThreaded jobs{128};
    std::map<uint32_t,Ref<Character>> characters;
    ~Impl(){
        for(auto& [id,c]:characters)c->RemoveFromPhysicsSystem();
    }
    explicit Impl(WorldConfig c):config(c){
        pairs.EnableCollision(0,0);
        layers.MapObjectToBroadPhaseLayer(0,BroadPhaseLayer(0));
        filter.emplace(layers,1,pairs,1);
        system.Init(config.body_capacity,0,1024,256,layers,*filter,pairs);
        system.SetGravity(Vec3::sZero());
    }
    uint32_t add(const Shape* shape,RVec3 position,Quat orientation){
        BodyCreationSettings settings(shape,position,orientation,EMotionType::Static,0);
        return add(settings,EActivation::DontActivate);
    }
    uint32_t add(const BodyCreationSettings& settings,EActivation activation){
        auto id=system.GetBodyInterface().CreateAndAddBody(settings,activation);
        if(id.IsInvalid())throw std::runtime_error("Jolt body capacity exceeded");
        ++count;++revision;
        return id.GetIndexAndSequenceNumber();
    }
};
JoltWorld::JoltWorld(const WorldConfig& config){
    static Runtime runtime;
    require(config.body_capacity&&config.body_capacity<=BodyID::cMaxBodyIndex&&
        finite(config.step_height_m)&&config.step_height_m>=0&&finite(config.ground_snap_m)&&
        config.ground_snap_m>=0&&finite(config.support_tolerance_m)&&config.support_tolerance_m>=0);
    impl_=std::make_unique<Impl>(config);
}
JoltWorld::~JoltWorld()=default;
std::unique_ptr<const Snapshot> JoltWorld::capture()const{
    auto saved=std::make_unique<Saved>();
    saved->layout=impl_->layout;
    saved->revision=impl_->revision;
    StateRecorderImpl stream;
    impl_->system.SaveState(stream);
    // 刚体世界不包含角色支撑面和本地上方向，按稳定编号单独保存。
    for(const auto& [id,actor]:impl_->characters){
        stream.Write(actor->GetUp());
        actor->SaveState(stream);
    }
    if(stream.IsFailed())throw std::runtime_error("physics capture failed");
    saved->state=stream.GetData();
    return saved;
}
bool JoltWorld::restore(const Snapshot& snapshot){
    auto* saved=dynamic_cast<const Saved*>(&snapshot);
    if(!saved||saved->layout!=impl_->layout||saved->revision!=impl_->revision)return false;
    const auto apply=[&](const Saved& data){
        StateRecorderImpl stream;
        stream.WriteBytes(data.state.data(),data.state.size());
        stream.Rewind();
        if(!impl_->system.RestoreState(stream))return false;
        for(auto& [id,actor]:impl_->characters){
            Vec3 up;
            stream.Read(up);
            actor->SetUp(up);
            actor->RestoreState(stream);
        }
        return !stream.IsFailed();
    };
    const auto before=capture();
    try{
        if(apply(*saved))return true;
    }catch(...){
        if(!apply(static_cast<const Saved&>(*before)))throw std::runtime_error("physics rollback failed");
        throw;
    }
    if(!apply(static_cast<const Saved&>(*before)))throw std::runtime_error("physics rollback failed");
    return false;
}
void JoltWorld::add_mesh(std::span<const Vector> points,std::span<const Triangle> faces){
    require(!points.empty()&&!faces.empty());
    for(auto point:points)require(finite(point));
    for(auto f:faces)for(auto i:f)require(i<points.size());
    VertexList vertices;
    for(auto p:points)vertices.emplace_back(p.x,p.y,p.z);
    IndexedTriangleList indices;
    for(auto t:faces)indices.emplace_back(t[0],t[1],t[2],0);
    auto shape=MeshShapeSettings(std::move(vertices),std::move(indices)).Create();
    if(shape.HasError())throw std::runtime_error(shape.GetError().c_str());
    impl_->add(shape.Get(),RVec3::sZero(),Quat::sIdentity());
}
uint32_t JoltWorld::add_cylinder(Vector base,Vector up,double radius,double height){
    require(finite(base)&&unit(up)&&positive(radius)&&positive(height*.5));
    const float half=float(height*.5);
    return impl_->add(new CylinderShape(half,float(radius),0),RVec3(vec(base)+vec(up)*half),rotation(up));
}
void JoltWorld::add_box(Vector center,Vector up,Vector half_extent){
    require(finite(center)&&unit(up)&&box(half_extent));
    impl_->add(new BoxShape(vec(half_extent),0),RVec3(vec(center)),rotation(up));
}
uint32_t JoltWorld::add_rigid_box(Vector center,Vector up,Vector forward,Vector extent,Motion motion,double mass,double friction){
    validate_axes(up,forward);
    require(box(extent)&&finite(center)&&finite(friction)&&friction>=0&&finite(mass)&&
            ((motion==Motion::dynamic&&positive(mass))||(motion==Motion::kinematic&&mass>=0)));
    auto type=motion==Motion::dynamic?EMotionType::Dynamic:EMotionType::Kinematic;
    BodyCreationSettings settings(new BoxShape(vec(extent),std::min(.05f,vec(extent).ReduceMin()*.5f)),RVec3(vec(center)),orientation(up,forward),type,0);
    settings.mFriction=float(friction);
    if(motion==Motion::dynamic){
        settings.mOverrideMassProperties=EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass=float(mass);
    }
    return impl_->add(settings,EActivation::Activate);
}
uint32_t JoltWorld::add_rigid_character(Vector center,Vector up,double radius,double height,double support_depth){
    require(finite(center)&&unit(up)&&positive(radius)&&positive(height*.5-radius)&&finite(support_depth));
    if(impl_->count>=impl_->config.body_capacity)throw std::runtime_error("Jolt body capacity exceeded");
    CharacterSettings settings;
    settings.mShape=new CapsuleShape(float(height*.5-radius),float(radius));
    settings.mUp=vec(up);
    settings.mFriction=.5f;
    settings.mSupportingVolume=Plane(Vec3::sAxisY(),float(support_depth));
    Ref<Character> actor=new Character(&settings,RVec3(vec(center)),rotation(up),0,&impl_->system);
    auto id=actor->GetBodyID().GetIndexAndSequenceNumber();
    impl_->characters.emplace(id,actor);
    actor->AddToPhysicsSystem();
    ++impl_->count;++impl_->revision;
    return id;
}
void JoltWorld::move_kinematic(uint32_t body,Vector center,Vector up,Vector forward,double dt){
    impl_->check(body);validate_axes(up,forward);
    require(positive(dt)&&finite(center)&&impl_->system.GetBodyInterface().GetMotionType(BodyID(body))==EMotionType::Kinematic);
    impl_->system.GetBodyInterface().MoveKinematic(BodyID(body),RVec3(vec(center)),orientation(up,forward),float(dt));
}
BodyState JoltWorld::body_state(uint32_t body)const{
    impl_->check(body);
    auto& bodies=impl_->system.GetBodyInterface();
    return {vector(bodies.GetPosition(BodyID(body))),vector(bodies.GetLinearVelocity(BodyID(body)))};
}
bool JoltWorld::support(uint32_t id,Support& out)const{
    require(impl_->characters.contains(id));
    const auto& c=*impl_->characters.at(id);
    if(c.GetGroundState()!=CharacterBase::EGroundState::OnGround)return false;
    auto body=c.GetGroundBodyID();
    if(!impl_->system.GetBodyInterface().IsAdded(body))return false;
    out={body.GetIndexAndSequenceNumber(),vector(impl_->system.GetBodyInterface().GetPointVelocity(body,c.GetGroundPosition()))};
    return true;
}
void JoltWorld::set_character_up(uint32_t id,Vector up){
    require(unit(up)&&impl_->characters.contains(id));
    auto& c=*impl_->characters.at(id);
    c.SetUp(vec(up));c.SetRotation(rotation(up));
}
void JoltWorld::set_velocity(uint32_t id,Vector velocity){
    impl_->check(id);
    require(finite(velocity)&&impl_->system.GetBodyInterface().GetMotionType(BodyID(id))!=EMotionType::Static);
    impl_->system.GetBodyInterface().SetLinearVelocity(BodyID(id),vec(velocity));
}
bool JoltWorld::touching(uint32_t a,uint32_t b)const{
    impl_->check(a);impl_->check(b);
    return impl_->system.WereBodiesInContact(BodyID(a),BodyID(b));
}
void JoltWorld::simulate(double dt,int substeps){
    require(positive(dt)&&substeps>0&&positive(dt/substeps));
    if(impl_->system.Update(float(dt),substeps,&impl_->scratch,&impl_->jobs)!=EPhysicsUpdateError::None)
        throw std::runtime_error("Jolt step failed");
    for(auto& [id,c]:impl_->characters)c->PostSimulation(float(impl_->config.support_tolerance_m));
}
void JoltWorld::remove(uint32_t body){
    impl_->check(body);
    --impl_->count;++impl_->revision;
    if(auto c=impl_->characters.find(body);c!=impl_->characters.end()){
        c->second->RemoveFromPhysicsSystem();
        impl_->characters.erase(c);
        return;
    }
    auto& bodies=impl_->system.GetBodyInterface();
    bodies.RemoveBody(BodyID(body));
    bodies.DestroyBody(BodyID(body));
}
void JoltWorld::optimize(){impl_->system.OptimizeBroadPhase();}
CharacterStep JoltWorld::move(Vector foot,Vector up,double radius,double height,Vector velocity,double dt,bool walk){
    require(finite(foot)&&unit(up)&&positive(radius)&&positive(height*.5)&&finite(velocity)&&positive(dt));
    auto& w=*impl_;
    const Vec3 normal=vec(up).Normalized();
    CharacterVirtualSettings settings;
    // 脚底是形状原点；角色和接触面都随当地重力方向旋转。
    const float half=float(height*.5);
    const float r=float(std::min(radius,height*.5));
    if(half>r)settings.mShape=new CapsuleShape(half-r,r);
    else settings.mShape=new SphereShape(r);
    settings.mShapeOffset=Vec3(0,half,0);
    settings.mSupportingVolume=Plane(Vec3::sAxisY(),-r);
    settings.mUp=normal;
    CharacterVirtual actor(&settings,RVec3(vec(foot)),rotation(up),0,&w.system);
    const auto broad=w.system.GetDefaultBroadPhaseLayerFilter(0);
    const auto objects=w.system.GetDefaultLayerFilter(0);
    actor.RefreshContacts(broad,objects,{},{},w.scratch);
    CharacterVirtual::ExtendedUpdateSettings step;
    step.mWalkStairsStepUp=walk?normal*float(w.config.step_height_m):Vec3::sZero();
    step.mStickToFloorStepDown=walk?-normal*float(w.config.ground_snap_m):Vec3::sZero();
    actor.SetLinearVelocity(vec(velocity));
    actor.ExtendedUpdate(float(dt),Vec3::sZero(),step,broad,objects,{},{},w.scratch);
    // 逻辑上着地的角色可能出生在网格弦面上方，首次接触也要执行贴地扫掠。
    if(walk&&!actor.IsSupported())
        actor.StickToFloor(step.mStickToFloorStepDown,broad,objects,{},{},w.scratch);
    const auto p=actor.GetPosition();
    bool ceiling=false;
    for(const auto& contact:actor.GetActiveContacts())
        if(contact.mHadCollision&&contact.mContactNormal.Dot(normal)<-.5f)ceiling=true;
    return {{p.GetX(),p.GetY(),p.GetZ()},actor.GetGroundState()==CharacterBase::EGroundState::OnGround,ceiling};
}
}
std::unique_ptr<World> make_world(const WorldConfig& config){
    return std::make_unique<JoltWorld>(config);
}
}
