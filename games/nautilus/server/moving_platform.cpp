#include "nautilus/core/timing.hpp"
#include "moving_platform.hpp"
#include "nautilus/sphere.hpp"
#include "gamekit/physics/physics.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace nautilus::lan {
namespace {
namespace physics=gamekit::physics;
physics::Vector vector(Vec3 v){return {v.x,v.y,v.z};}
Vec3 local(physics::Vector v){return {v.x,v.y,v.z};}
Vec3 normalized(Vec3 v){return scale(v,1./std::sqrt(dot(v,v)));}
constexpr double deck_speed=2.,half_deck_height=.25,player_half_height=.85;
void vector_json(std::ostream& out,physics::Vector v){out<<'['<<v.x<<','<<v.y<<','<<v.z<<']';}
}

struct MovingPlatform::Scene {
    std::unique_ptr<physics::World> world=physics::make_world({16});
    physics::BodyHandle deck,box;
    struct Seat {
        physics::BodyHandle actor;
        uint64_t session=0,sequence=0;
        int walk=0;
        bool jump=false;
    };
    std::array<Seat,2> seats;
    uint64_t tick=0,next_session=1;
    double last_step_us=0,radius,gravity,jump_speed;
    double angle()const{return tick*motion_step_s*deck_speed/radius;}
    static Vec3 up(double a){return {std::cos(a),0,std::sin(a)};}
    static Vec3 forward(double a){return {-std::sin(a),0,std::cos(a)};}
    Scene(double r,double g,double jump):radius(r),gravity(g),jump_speed(jump){
        auto normal=vector(up(0)),front=vector(forward(0));
        deck=world->add_rigid_box({.pose={{r,0,0},normal,front},.half_extent={4,half_deck_height,8},
                                   .motion=physics::Motion::kinematic,.mass_kg=0,.friction=.9});
        box=world->add_rigid_box({.pose={{r+.66,1,0},normal,front},.half_extent={.4,.4,.4},
                                  .motion=physics::Motion::dynamic,.mass_kg=12,.friction=.7});
        for(size_t i=0;i<seats.size();++i){
            seats[i].actor=world->add_character({
                .center={r+half_deck_height+player_half_height+.025,i==0?1.:-1.,i==0?-1.6:0.},
                .up=normal,.shape={.35,2*player_half_height},.support_depth=.45
            });
        }
    }
    std::optional<physics::Vector> deck_velocity(physics::BodyHandle id)const{
        const auto contact=world->support(id);
        if(!contact||contact->body!=deck)return std::nullopt;
        return contact->velocity;
    }
    void step(){
        const auto start=std::chrono::steady_clock::now();
        constexpr double dt=motion_step_s;
        const double a=angle();
        ++tick;
        world->move_kinematic(deck,{vector(scale(up(angle()),radius)),vector(up(angle())),vector(forward(angle()))},dt);
        // 重力沿各自位置指向星心；站立时继承平台接触点的平移和旋转速度。
        const auto cargo=world->body_state(box);
        world->set_velocity(box,vector(sub(local(cargo.velocity),scale(normalized(local(cargo.position)),gravity*dt))));
        for(auto& s:seats){
            const auto body=world->body_state(s.actor);
            const auto radial=normalized(local(body.position));
            world->set_character_up(s.actor,vector(radial));
            Vec3 velocity=local(body.velocity);
            if(const auto platform=deck_velocity(s.actor)){
                velocity=add(local(*platform),scale(toward(radial,forward(a)),s.walk*2.5));
                if(s.jump)velocity=add(velocity,scale(radial,jump_speed));
            }
            world->set_velocity(s.actor,vector(sub(velocity,scale(radial,gravity*dt))));
            s.jump=false;
        }
        world->simulate(dt,2);
        last_step_us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    }
};

MovingPlatform::MovingPlatform(double r,double g,double jump):scene_(std::make_unique<Scene>(r,g,jump)){}
MovingPlatform::~MovingPlatform()=default;
uint64_t MovingPlatform::join_player(int seat){
    auto& s=scene_->seats.at(seat-1);
    if(s.session)return 0;
    s.sequence=0;
    return s.session=scene_->next_session++;
}
void MovingPlatform::leave_player(uint64_t session){
    for(auto& s:scene_->seats)if(s.session==session){s.session=0;s.walk=0;s.jump=false;}
}
bool command(MovingPlatform& world,uint64_t session,const std::string& line,int& result){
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
void MovingPlatform::update(unsigned ms){
    if(ms!=simulation_step_ms)throw std::invalid_argument("moving platform requires one simulation step");
    if(scene_->seats[0].session&&scene_->seats[1].session)scene_->step();
}
std::string MovingPlatform::snapshot(int seat)const{
    const auto& s=*scene_;
    std::ostringstream out;
    out<<std::setprecision(9)<<"{\"seat\":"<<seat<<",\"tick\":"<<s.tick
       <<",\"gravity_mps2\":"<<s.gravity<<",\"step_us\":"<<s.last_step_us<<",\"deck\":";
    vector_json(out,s.world->body_state(s.deck).position);
    out<<",\"forward\":";vector_json(out,vector(Scene::forward(s.angle())));
    out<<",\"box\":";vector_json(out,s.world->body_state(s.box).position);
    out<<",\"players\":[";
    for(size_t i=0;i<2;++i){
        if(i)out<<',';
        const auto id=s.seats[i].actor;
        const auto body=s.world->body_state(id);
        out<<"{\"p\":";vector_json(out,body.position);
        out<<",\"v\":";vector_json(out,body.velocity);
        out<<",\"on_deck\":"<<(s.deck_velocity(id)?"true":"false")
           <<",\"touching_box\":"<<(s.world->touching(id,s.box)?"true":"false")
           <<",\"ack\":"<<s.seats[i].sequence<<'}';
    }
    return out.str()+"]}\n";
}
}
