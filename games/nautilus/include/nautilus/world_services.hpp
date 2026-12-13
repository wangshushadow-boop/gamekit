#pragma once
#include "nautilus/business/simulation/characters.hpp"
#include "nautilus/business/community/social.hpp"
#include "nautilus/scene_message.hpp"
#include "nautilus/business/expedition/vehicles.hpp"
#include "nautilus/business/community/diplomacy.hpp"
#include "nautilus/business/expedition/exploration.hpp"
#include "nautilus/business/civilization/payments.hpp"
#include "nautilus/business/community/property.hpp"
#include "nautilus/business/expedition/quests.hpp"
#include "nautilus/business/expedition/space_travel.hpp"
#include "nautilus/business/industry/terraforming.hpp"
#include "nautilus/business/industry/construction.hpp"
#include "nautilus/business/expedition/dungeons.hpp"
#include "nautilus/business/community/law_enforcement.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus {
class GameHost;
// 宿主独占的跨场景业务。驻留、资产和控制资格始终从当前宿主查询。
class WorldServices {
public:
    explicit WorldServices(GameHost& host):host_(host){}
    WorldServices(const WorldServices&)=delete;
    WorldServices& operator=(const WorldServices&)=delete;
    // 跨目录、角色或场景的提交必须建立共同基线后才可继续增量保存。
    uint64_t checkpoint_revision()const noexcept{return checkpoint_revision_;}
    using Membership=business::community::social::MembershipView;
    std::optional<Membership> membership(uint64_t player)const;
    enum class Contact {request,accept,decline,remove,block,unblock};
    bool contact(const InstanceBinding&,uint64_t target,Contact action);
    bool create_party(const InstanceBinding& leader);
    bool invite_member(const InstanceBinding& leader,uint64_t target);
    bool join_party(const InstanceBinding& member,uint64_t party);
    bool leave_party(const InstanceBinding& member);
    std::optional<std::vector<InstanceBinding>> travel_party(const InstanceBinding& leader,
        uint64_t membership_revision,InstanceAddress destination);
    using Vehicle=business::expedition::vehicles::VehicleView;
    using Relation=business::community::diplomacy::RelationView;
    using Term=business::community::diplomacy::Term;
    bool create_ship(uint64_t ship,InstanceAddress address,size_t seats,std::vector<uint64_t> cargo={});
    std::optional<Vehicle> ship(uint64_t id)const;
    bool board(const InstanceBinding&,uint64_t ship,size_t seat,double distance_m,double reach_m);
    bool disembark(const InstanceBinding&,uint64_t ship);
    Relation relation(uint64_t first,uint64_t second)const;
    bool sign(const InstanceBinding& proposer,const business::community::diplomacy::Treaty&,
              std::optional<InstanceBinding> partner={});
    using Fact=business::expedition::exploration::Fact;
    using Quote=business::civilization::payments::Quote;
    using Action=business::community::property::Action;
    using Access=business::community::property::AccessDecision;
    std::optional<Fact> survey(const InstanceBinding&,uint32_t discovery);
    std::optional<Fact> discovery(uint64_t fact)const;
    std::optional<Quote> planet_quote(const InstanceBinding&,uint64_t planet)const;
    bool buy_planet(const InstanceBinding&,uint64_t request,const Quote&);
    Access access(uint64_t player,uint64_t planet,Action action,uint64_t principal=0)const;
    bool safety(const InstanceBinding&,uint64_t planet,bool enable,bool in_combat);
    bool delegate(const InstanceBinding&,uint64_t planet,uint64_t agent,Action,bool grant);
    using Quest=business::expedition::quests::QuestView;
    bool accept_survey(const InstanceBinding&,uint64_t round,uint64_t target,QuestReward reward);
    std::optional<Quest> quest(uint64_t character,uint64_t round)const;
    bool claim_survey(const InstanceBinding&,uint64_t round);
    using Route=business::expedition::space_travel::RouteView;
    bool set_route(uint64_t route,InstanceAddress from,InstanceAddress to,int64_t cost,uint32_t risk,
                   bool open=true,bool wormhole=false);
    std::optional<Route> voyage(const InstanceBinding&,uint64_t ship,InstanceAddress destination,uint64_t berth)const;
    bool sail(const InstanceBinding& pilot,const Route&,size_t cargo_capacity,uint64_t request);
    using GroundPlan=business::industry::terraforming::Plan;
    using GroundView=business::industry::terraforming::TerrainView;
    using Edits=business::industry::terraforming::Edits;
    std::optional<GroundView> ground(uint64_t planet,uint32_t region)const;
    std::optional<GroundPlan> preview(const InstanceBinding&,uint32_t region,const Edits&);
    bool terraform(const InstanceBinding&,const GroundPlan&);
    using BuildPlan=business::industry::construction::Plan;
    using Building=business::industry::construction::BuildingView;
    std::optional<BuildPlan> plan_build(const InstanceBinding&,uint32_t region,uint32_t kind,
                                        const std::vector<uint32_t>& cells,uint32_t entrance)const;
    bool build(const InstanceBinding&,const BuildPlan&);
    std::optional<Building> building(uint64_t id)const;
    using Challenge=business::expedition::dungeons::ChallengeView;
    std::optional<Challenge> enter_challenge(const InstanceBinding&);
    bool advance_challenge(const InstanceBinding&,uint64_t generation,uint64_t target,uint64_t fact);
    bool reset_challenge(const InstanceBinding&,uint64_t generation);
    using Incident=business::community::law_enforcement::IncidentView;
    std::optional<Incident> report_invasion(const InstanceBinding& attacker,uint64_t planet,uint64_t incident);
    std::vector<Incident> reinforcements()const;
private:
    friend class GameHost;
    uint64_t checkpoint_revision_=0;
    YAML::Node save()const;
    bool restore(const YAML::Node& snapshot);
    GameHost& host_;
    business::industry::construction::Service construction_;
    business::expedition::dungeons::Service dungeons_;
    business::community::law_enforcement::Service law_enforcement_;
    std::optional<business::expedition::dungeons::Party> challenge_party(const InstanceBinding&)const;
    business::expedition::quests::Service quests_;
    business::expedition::space_travel::Service space_travel_;
    business::industry::terraforming::Service terraforming_;
    void restore_ground(class SurfaceScene&)const;
    business::expedition::exploration::Service exploration_;
    business::civilization::payments::Service payments_;
    business::community::property::Service property_;
    business::expedition::vehicles::Service vehicles_;
    business::community::diplomacy::Service diplomacy_;
    business::community::social::Service social_;
    business::simulation::characters::Service professions_;
};
}
