#include "jolt_platform.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/Character.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace nautilus::lan {
namespace {
using namespace JPH;
struct Runtime {
    Runtime(){
        RegisterDefaultAllocator();
        Factory::sInstance=new Factory;
        RegisterTypes();
    }
    ~Runtime(){UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;}
};
constexpr float deck_speed=2.f;
constexpr float half_deck_height=.25f;
constexpr float player_half_height=.85f;
template<class V> void vector_json(std::ostream& out,const V& v){
    out<<'['<<v.GetX()<<','<<v.GetY()<<','<<v.GetZ()<<']';
}
}

struct JoltPlatform::Scene {
    Runtime runtime;
    ObjectLayerPairFilterTable pairs{1};
    BroadPhaseLayerInterfaceTable layers{1,1};
    std::optional<ObjectVsBroadPhaseLayerFilterTable> filter;
    TempAllocatorImpl scratch{4*1024*1024};
    JobSystemSingleThreaded jobs{128};
    PhysicsSystem physics;
    BodyID deck,box;
    struct Seat {
        Ref<Character> actor;
        uint64_t session=0,sequence=0;
        int walk=0;
        bool jump=false;
    };
    std::array<Seat,2> seats;
    uint64_t tick=0,next_session=1;
    double last_step_us=0;
    float radius,gravity,jump_speed;
    float angle()const{return static_cast<float>(tick*.02*deck_speed/radius);}
    static Vec3 up(float a){return {std::cos(a),0,std::sin(a)};}
    static Vec3 forward(float a){return {-std::sin(a),0,std::cos(a)};}
    static Quat rotation(float a){
        return Quat::sRotation(Vec3::sAxisY(),-a)*Quat::sRotation(Vec3::sAxisZ(),-.5f*JPH_PI);
    }
    Scene(double r,double g,double jump):radius(r),gravity(g),jump_speed(jump){
        pairs.EnableCollision(0,0);
        layers.MapObjectToBroadPhaseLayer(0,BroadPhaseLayer(0));
        // 广相过滤表在构造时复制规则，必须先配置对象层和映射。
        filter.emplace(layers,1,pairs,1);
        physics.Init(16,0,64,32,layers,*filter,pairs);
        physics.SetGravity(Vec3::sZero());
        auto& bodies=physics.GetBodyInterface();
        const RVec3 center(radius,0,0);
        BodyCreationSettings platform(new BoxShape({4,half_deck_height,8}),center,rotation(0),EMotionType::Kinematic,0);
        platform.mFriction=.9f;
        deck=bodies.CreateAndAddBody(platform,EActivation::Activate);
        BodyCreationSettings cargo(new BoxShape({.4f,.4f,.4f}),center+Vec3(.66f,1,0),rotation(0),EMotionType::Dynamic,0);
        cargo.mOverrideMassProperties=EOverrideMassProperties::CalculateInertia;
        cargo.mMassPropertiesOverride.mMass=12;
        cargo.mFriction=.7f;
        box=bodies.CreateAndAddBody(cargo,EActivation::Activate);
        CharacterSettings settings;
        settings.mShape=new CapsuleShape(.5f,.35f);
        settings.mUp=up(0);
        settings.mFriction=.5f;
        settings.mSupportingVolume=Plane(Vec3::sAxisY(),.45f);
        for(size_t i=0;i<seats.size();++i){
            const Vec3 offset(half_deck_height+player_half_height+.025f,i==0?1.f:-1.f,i==0?-1.6f:0.f);
            seats[i].actor=new Character(&settings,center+offset,rotation(0),i+1,&physics);
            seats[i].actor->AddToPhysicsSystem();
        }
    }
    ~Scene(){
        for(auto& s:seats){s.actor->RemoveFromPhysicsSystem();s.actor=nullptr;}
        auto& bodies=physics.GetBodyInterface();
        for(auto id:{box,deck}){bodies.RemoveBody(id);bodies.DestroyBody(id);}
    }
    bool on_deck(const Character& c)const{
        return c.GetGroundState()==CharacterBase::EGroundState::OnGround&&c.GetGroundBodyID()==deck;
    }
    void step(){
        const auto start=std::chrono::steady_clock::now();
        constexpr float dt=.02f;
        auto& bodies=physics.GetBodyInterface();
        const float a=angle();
        ++tick;
        bodies.MoveKinematic(deck,RVec3(up(angle())*radius),rotation(angle()),dt);
        // 世界默认重力为零，每个动态体沿自身位置的径向加速。
        bodies.AddLinearVelocity(box,-Vec3(bodies.GetPosition(box)).Normalized()*gravity*dt);
        for(auto& s:seats){
            auto& c=*s.actor;
            const Vec3 radial=Vec3(c.GetPosition()).Normalized();
            c.SetUp(radial);
            c.SetRotation(Quat::sFromTo(Vec3::sAxisY(),radial));
            Vec3 velocity=c.GetLinearVelocity();
            if(on_deck(c)){
                // 接触点速度包括平台的平移与旋转。离地后保留起跳速度。
                velocity=bodies.GetPointVelocity(deck,c.GetGroundPosition());
                const Vec3 tangent=(forward(a)-radial*forward(a).Dot(radial)).Normalized();
                velocity+=tangent*(s.walk*2.5f);
                if(s.jump)velocity+=radial*jump_speed;
            }
            c.SetLinearVelocity(velocity-radial*(gravity*dt));
            s.jump=false;
        }
        if(physics.Update(dt,2,&scratch,&jobs)!=EPhysicsUpdateError::None)
            throw std::runtime_error("Jolt platform update failed");
        for(auto& s:seats)s.actor->PostSimulation(.025f);
        last_step_us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    }
};

JoltPlatform::JoltPlatform(double r,double g,double jump):scene_(std::make_unique<Scene>(r,g,jump)){}
JoltPlatform::~JoltPlatform()=default;
uint64_t JoltPlatform::join_player(int seat){
    auto& s=scene_->seats.at(seat-1);
    if(s.session)return 0;
    s.sequence=0;
    return s.session=scene_->next_session++;
}
void JoltPlatform::leave_player(uint64_t session){
    for(auto& s:scene_->seats)if(s.session==session){s.session=0;s.walk=0;s.jump=false;}
}
bool command(JoltPlatform& world,uint64_t session,const std::string& line,int& result){
    std::istringstream in(line);
    std::string op;
    int64_t seq;
    int walk,jump;
    if(!(in>>op>>seq>>walk>>jump)||op!="MOVE"||seq<=0||walk< -1||walk>1||
       (jump!=0&&jump!=1)||!(in>>std::ws).eof())return false;
    for(auto& s:world.scene_->seats)if(s.session==session){
        if(uint64_t(seq)>s.sequence){s.sequence=seq;s.walk=walk;s.jump|=jump!=0;}
        result=0;return true;
    }
    return false;
}
void JoltPlatform::update(unsigned ms){
    if(ms!=20)throw std::invalid_argument("Jolt platform requires 20 ms ticks");
    if(scene_->seats[0].session&&scene_->seats[1].session)scene_->step();
}
std::string JoltPlatform::snapshot(int seat)const{
    const auto& s=*scene_;
    const auto& bodies=s.physics.GetBodyInterface();
    std::ostringstream out;
    out<<std::setprecision(9)<<"{\"seat\":"<<seat<<",\"tick\":"<<s.tick
       <<",\"gravity_mps2\":"<<s.gravity<<",\"step_us\":"<<s.last_step_us<<",\"deck\":";
    vector_json(out,bodies.GetPosition(s.deck));
    out<<",\"forward\":";vector_json(out,Scene::forward(s.angle()));
    out<<",\"box\":";vector_json(out,bodies.GetPosition(s.box));
    out<<",\"players\":[";
    for(size_t i=0;i<2;++i){
        if(i)out<<',';
        const auto& actor=*s.seats[i].actor;
        out<<"{\"p\":";vector_json(out,actor.GetPosition());
        out<<",\"v\":";vector_json(out,actor.GetLinearVelocity());
        out<<",\"on_deck\":"<<(s.on_deck(actor)?"true":"false")
           <<",\"touching_box\":"<<(s.physics.WereBodiesInContact(actor.GetBodyID(),s.box)?"true":"false")
           <<",\"ack\":"<<s.seats[i].sequence<<'}';
    }
    return out.str()+"]}\n";
}
}
