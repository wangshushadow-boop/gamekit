#include "gamekit/physics/world.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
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
    Runtime(){RegisterDefaultAllocator(); Factory::sInstance=new Factory; RegisterTypes();}
    ~Runtime(){UnregisterTypes(); delete Factory::sInstance; Factory::sInstance=nullptr;}
};
Vec3 vec(Vector v){return {float(v.x),float(v.y),float(v.z)};}
Quat rotation(Vector up){return Quat::sFromTo(Vec3::sAxisY(),vec(up).Normalized());}
Quat orientation(Vector up,Vector forward){
    auto y=vec(up).Normalized(),x=y.Cross(vec(forward)).Normalized(),z=x.Cross(y);
    return Mat44(Vec4(x,0),Vec4(y,0),Vec4(z,0),Vec3::sZero()).GetQuaternion();
}
template<class V> Vector vector(const V& v){return {v.GetX(),v.GetY(),v.GetZ()};}
}
struct World::Impl {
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
    explicit Impl(uint32_t capacity){
        pairs.EnableCollision(0,0);
        layers.MapObjectToBroadPhaseLayer(0,BroadPhaseLayer(0));
        filter.emplace(layers,1,pairs,1);
        system.Init(capacity,0,1024,256,layers,*filter,pairs);
        system.SetGravity(Vec3::sZero());
    }
    uint32_t add(const Shape* shape,RVec3 position,Quat orientation){
        BodyCreationSettings settings(shape,position,orientation,EMotionType::Static,0);
        return add(settings,EActivation::DontActivate);
    }
    uint32_t add(const BodyCreationSettings& settings,EActivation activation){
        auto id=system.GetBodyInterface().CreateAndAddBody(settings,activation);
        if(id.IsInvalid())throw std::runtime_error("Jolt body capacity exceeded");
        return id.GetIndexAndSequenceNumber();
    }
};
World::World(uint32_t capacity){
    static Runtime runtime;
    impl_=std::make_unique<Impl>(capacity);
}
World::~World()=default;
void World::add_mesh(std::span<const Vector> points,std::span<const Triangle> faces){
    VertexList vertices;
    for(auto p:points)vertices.emplace_back(p.x,p.y,p.z);
    IndexedTriangleList indices;
    for(auto t:faces)indices.emplace_back(t[0],t[1],t[2],0);
    auto shape=MeshShapeSettings(std::move(vertices),std::move(indices)).Create();
    if(shape.HasError())throw std::runtime_error(shape.GetError().c_str());
    impl_->add(shape.Get(),RVec3::sZero(),Quat::sIdentity());
}
uint32_t World::add_cylinder(Vector base,Vector up,double radius,double height){
    const float half=float(height*.5);
    return impl_->add(new CylinderShape(half,float(radius),0),RVec3(vec(base)+vec(up)*half),rotation(up));
}
void World::add_box(Vector center,Vector up,Vector half_extent){
    impl_->add(new BoxShape(vec(half_extent),0),RVec3(vec(center)),rotation(up));
}
uint32_t World::add_rigid_box(Vector center,Vector up,Vector forward,Vector extent,Motion motion,double mass,double friction){
    auto type=motion==Motion::dynamic?EMotionType::Dynamic:EMotionType::Kinematic;
    BodyCreationSettings settings(new BoxShape(vec(extent)),RVec3(vec(center)),orientation(up,forward),type,0);
    settings.mFriction=float(friction);
    if(motion==Motion::dynamic){
        settings.mOverrideMassProperties=EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass=float(mass);
    }
    return impl_->add(settings,EActivation::Activate);
}
uint32_t World::add_rigid_character(Vector center,Vector up,double radius,double height,double support_depth){
    CharacterSettings settings;
    settings.mShape=new CapsuleShape(float(height*.5-radius),float(radius));
    settings.mUp=vec(up);
    settings.mFriction=.5f;
    settings.mSupportingVolume=Plane(Vec3::sAxisY(),float(support_depth));
    Ref<Character> actor=new Character(&settings,RVec3(vec(center)),rotation(up),0,&impl_->system);
    actor->AddToPhysicsSystem();
    auto id=actor->GetBodyID().GetIndexAndSequenceNumber();
    impl_->characters.emplace(id,actor);
    return id;
}
void World::move_kinematic(uint32_t body,Vector center,Vector up,Vector forward,double dt){
    impl_->system.GetBodyInterface().MoveKinematic(BodyID(body),RVec3(vec(center)),orientation(up,forward),float(dt));
}
BodyState World::body_state(uint32_t body)const{
    auto& bodies=impl_->system.GetBodyInterface();
    return {vector(bodies.GetPosition(BodyID(body))),vector(bodies.GetLinearVelocity(BodyID(body)))};
}
bool World::support(uint32_t id,Support& out)const{
    const auto& c=*impl_->characters.at(id);
    if(c.GetGroundState()!=CharacterBase::EGroundState::OnGround)return false;
    auto body=c.GetGroundBodyID();
    out={body.GetIndexAndSequenceNumber(),vector(impl_->system.GetBodyInterface().GetPointVelocity(body,c.GetGroundPosition()))};
    return true;
}
void World::set_character_up(uint32_t id,Vector up){
    auto& c=*impl_->characters.at(id);
    c.SetUp(vec(up));c.SetRotation(rotation(up));
}
void World::set_velocity(uint32_t id,Vector velocity){impl_->system.GetBodyInterface().SetLinearVelocity(BodyID(id),vec(velocity));}
bool World::touching(uint32_t a,uint32_t b)const{return impl_->system.WereBodiesInContact(BodyID(a),BodyID(b));}
void World::simulate(double dt,int substeps){
    if(impl_->system.Update(float(dt),substeps,&impl_->scratch,&impl_->jobs)!=EPhysicsUpdateError::None)
        throw std::runtime_error("Jolt step failed");
    for(auto& [id,c]:impl_->characters)c->PostSimulation(.025f);
}
void World::remove(uint32_t body){
    if(auto c=impl_->characters.find(body);c!=impl_->characters.end()){
        c->second->RemoveFromPhysicsSystem();
        impl_->characters.erase(c);
        return;
    }
    auto& bodies=impl_->system.GetBodyInterface();
    bodies.RemoveBody(BodyID(body));
    bodies.DestroyBody(BodyID(body));
}
void World::optimize(){impl_->system.OptimizeBroadPhase();}
CharacterStep World::move(Vector foot,Vector up,double radius,double height,Vector velocity,double dt,bool walk){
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
    step.mWalkStairsStepUp=walk?normal*.22f:Vec3::sZero();
    step.mStickToFloorStepDown=walk?-normal*.25f:Vec3::sZero();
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
