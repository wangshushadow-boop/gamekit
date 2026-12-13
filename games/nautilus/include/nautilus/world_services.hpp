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
#include "nautilus/business/civilization/population.hpp"
#include "nautilus/business/industry/supply_networks.hpp"
#include "nautilus/business/expedition/world_events.hpp"
#include "nautilus/business/civilization/commerce.hpp"
#include "nautilus/business/civilization/research.hpp"
#include "nautilus/business/industry/production.hpp"
#include "nautilus/business/community/warfare.hpp"
#include "nautilus/business/civilization/city_services.hpp"
#include "nautilus/business/industry/planetary_engineering.hpp"
#include "nautilus/business/civilization/offline.hpp"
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
    struct ContactView {
        uint64_t player;
        bool together,friends,received,sent,blocked,can_invite;
    };
    std::vector<ContactView> contacts(const InstanceBinding&)const;
    bool contact(const InstanceBinding&,uint64_t target,Contact action);
    auto party_members(uint64_t party)const{return social_.party_members(party);}
    uint64_t party_invitation(uint64_t player)const{return social_.party_invitation(player);}
    bool create_party(const InstanceBinding& leader);
    bool invite_member(const InstanceBinding& leader,uint64_t target);
    bool join_party(const InstanceBinding& member,uint64_t party);
    bool decline_party(const InstanceBinding& member,uint64_t party);
    bool leave_party(const InstanceBinding& member);
    std::optional<std::vector<InstanceBinding>> travel_party(const InstanceBinding& leader,
        uint64_t membership_revision,InstanceAddress destination);
    using Vehicle=business::expedition::vehicles::VehicleView;
    static constexpr uint64_t shuttle_id=1ULL<<48;
    using Relation=business::community::diplomacy::RelationView;
    using Term=business::community::diplomacy::Term;
    bool create_ship(uint64_t ship,InstanceAddress address,size_t seats,std::vector<uint64_t> cargo={});
    std::optional<Vehicle> ship(uint64_t id)const;
    uint64_t aboard(uint64_t character)const{return vehicles_.aboard(character);}
    bool board(const InstanceBinding&,uint64_t ship,size_t seat,double distance_m,double reach_m);
    bool disembark(const InstanceBinding&,uint64_t ship);
    Relation relation(uint64_t first,uint64_t second)const;
    bool sign(const InstanceBinding& proposer,const business::community::diplomacy::Treaty&,
              std::optional<InstanceBinding> partner={});
    using Fact=business::expedition::exploration::Fact;
    using Quote=business::civilization::payments::Quote;
    using Action=business::community::property::Action;
    using Access=business::community::property::AccessDecision;
    std::optional<Fact> survey(const InstanceBinding&,uint32_t discovery)const;
    std::optional<Fact> discovery(uint64_t fact)const;
    std::optional<Quote> planet_quote(const InstanceBinding&,uint64_t planet)const;
    bool buy_planet(const InstanceBinding&,uint64_t request,const Quote&);
    Access access(uint64_t player,uint64_t planet,Action action,uint64_t principal=0)const;
    bool safety(const InstanceBinding&,uint64_t planet,bool enable);
    auto declaration(uint64_t planet)const{return property_.declaration(planet);}
    uint64_t declaration_wait_ticks()const;
    bool in_combat(uint64_t player)const{
        return law_enforcement_.in_combat(player)||warfare_.active_for(player).has_value();
    }
    bool delegate(const InstanceBinding&,uint64_t planet,uint64_t agent,Action,bool grant);
    auto delegates(const InstanceBinding& owner,uint64_t planet)const{
        return property_.delegates(owner.player_id,planet);
    }
    using Quest=business::expedition::quests::QuestView;
    uint64_t survey_day()const;
    std::optional<business::expedition::quests::JournalView> journal(const InstanceBinding&)const;
    std::pair<QuestReward,business::expedition::quests::Sample> sample_terms()const;
    std::optional<Quest> accept_daily(const InstanceBinding&,uint64_t desk);
    bool accept_survey(const InstanceBinding&,uint64_t round,uint64_t target,QuestReward reward,
                       std::optional<business::expedition::quests::Sample> sample={});
    bool deliver_sample(const InstanceBinding&,uint64_t round);
    std::optional<Quest> quest(uint64_t character,uint64_t round)const;
    bool claim_survey(const InstanceBinding&,uint64_t round);
    using Route=business::expedition::space_travel::RouteView;
    bool set_route(uint64_t route,InstanceAddress from,InstanceAddress to,int64_t cost,uint32_t risk,
                   bool open=true,bool wormhole=false);
    std::optional<Route> voyage(const InstanceBinding&,uint64_t ship,InstanceAddress destination,uint64_t berth)const;
    std::vector<Route> shuttle_routes(const InstanceBinding& pilot)const;
    bool sail(const InstanceBinding& pilot,const Route&,size_t cargo_capacity,uint64_t request);
    using GroundPlan=business::industry::terraforming::Plan;
    using GroundView=business::industry::terraforming::TerrainView;
    using Edits=business::industry::terraforming::Edits;
    std::optional<GroundView> ground(uint64_t planet,uint32_t region)const;
    std::optional<GroundPlan> preview(const InstanceBinding&,uint32_t region,const Edits&)const;
    bool terraform(const InstanceBinding&,const GroundPlan&);
    using BuildPlan=business::industry::construction::Plan;
    using Building=business::industry::construction::BuildingView;
    std::optional<BuildPlan> plan_build(const InstanceBinding&,uint32_t region,uint32_t kind,
                                        const std::vector<uint32_t>& cells,uint32_t entrance)const;
    bool build(const InstanceBinding&,const BuildPlan&);
    std::optional<Building> building(uint64_t id)const;
    std::vector<Building> buildings(uint64_t planet)const{return construction_.buildings(planet);}
    using Challenge=business::expedition::dungeons::ChallengeView;
    std::optional<Challenge> challenge_assignment(const InstanceBinding&,InstanceAddress dungeon)const;
    std::optional<Challenge> enter_challenge(const InstanceBinding&)const;
    bool accept_challenge(const InstanceBinding&,uint64_t venue,InstanceAddress dungeon);
    bool interact_challenge(const InstanceBinding&,uint64_t generation,uint64_t target);
    bool claim_challenge(const InstanceBinding&,uint64_t generation);
    bool claim_event(const InstanceBinding&,uint64_t id,uint64_t round);
    bool reset_challenge(const InstanceBinding&,uint64_t generation);
    using Incident=business::community::law_enforcement::IncidentView;
    std::vector<Incident> reinforcements()const;
    using Job=business::civilization::population::Assignment;
    using Workforce=business::civilization::population::WorkforceView;
    bool move_in(const InstanceBinding&,uint64_t resident,uint64_t home);
    bool passable(uint64_t planet,uint32_t region,uint32_t cell)const;
    bool start_shift(const InstanceBinding&,uint64_t period,const std::vector<Job>&);
    std::optional<Workforce> settlement(uint64_t planet)const;
    using Link=business::industry::supply_networks::Link;
    using Demand=business::industry::supply_networks::Demand;
    using Supply=business::industry::supply_networks::SupplyView;
    using Shipment=business::industry::supply_networks::Shipment;
    auto network(uint64_t planet)const{return supply_networks_.network(planet);}
    bool connect(const InstanceBinding&,uint64_t revision,std::vector<Link>);
    bool power_grid(const InstanceBinding&,uint64_t period,uint64_t generator,const std::vector<Demand>&);
    std::optional<Supply> supply(uint64_t facility)const;
    std::optional<Shipment> dispatch(const InstanceBinding&,uint64_t destination,uint64_t period,int64_t load);
    std::optional<Shipment> arrive(uint64_t id);
    using Event=business::expedition::world_events::EventView;
    using EventPlan=business::expedition::world_events::Plan;
    using Contribution=business::expedition::world_events::Kind;
    using Outcome=business::expedition::world_events::Outcome;
    std::optional<Event> schedule_event(const EventPlan&);
    std::optional<Event> current_event()const;
    uint64_t event_tick()const noexcept{return world_events_.now();}
    std::optional<Event> event(uint64_t id,uint64_t round)const;
    bool contribute(const InstanceBinding&,uint64_t id,uint64_t round,uint64_t fact,Contribution,uint64_t amount);
    bool finish_event(uint64_t id,uint64_t round,Outcome);
    std::vector<uint64_t> winners(uint64_t id,uint64_t round)const;
    bool deploy(InstanceAddress address);
    using Terms=business::civilization::commerce::Terms;
    using Order=business::civilization::commerce::OrderView;
    std::optional<Order> order(uint64_t id)const;
    std::vector<Order> orders_for(const InstanceBinding&)const;
    std::vector<std::string> trade_goods()const;
    std::string trade_item_name(std::string_view item)const;
    struct Consignment {
        uint64_t delivery,due_at;
        Shipment shipment;
        bool seller_online;
    };
    std::vector<Consignment> consignments(const InstanceBinding&)const;
    struct Parcel {
        uint64_t delivery,order;
        std::string item;
        uint32_t quantity;
    };
    std::vector<Parcel> parcels(const InstanceBinding&)const;
    bool trade(const InstanceBinding& buyer,const InstanceBinding& seller,const Terms&);
    bool fulfill(const InstanceBinding& buyer,const InstanceBinding& seller,uint64_t order,
                 uint64_t delivery,uint32_t quantity,uint64_t revision);
    bool expire(const InstanceBinding& buyer,const InstanceBinding& seller,uint64_t order,uint64_t request);
    std::optional<Shipment> dispatch_order(const InstanceBinding& seller,const InstanceBinding& carrier,
        uint64_t order,uint64_t delivery,uint32_t quantity,uint64_t revision,uint64_t destination,uint64_t period);
    bool deliver_order(const InstanceBinding& carrier,uint64_t delivery);
    bool claim_delivery(const InstanceBinding& buyer,uint64_t delivery);
    std::optional<business::civilization::payments::PaymentView> payment(uint64_t order)const;
    auto inbox(uint64_t player)const{return social_.inbox(player);}
    using Technology=gamekit::research::Technology;
    using TechnologyView=business::civilization::research::TechnologyView;
    bool start_research(const InstanceBinding&,uint64_t project,const std::vector<Technology>&);
    bool authorize_research(const InstanceBinding&,uint64_t project,uint64_t member,bool enable);
    bool research(const InstanceBinding&,uint64_t project,uint64_t input,uint64_t tech,uint64_t sample,uint32_t quantity);
    std::optional<TechnologyView> technology(uint64_t project,uint64_t tech)const;
    auto research_projects(uint64_t character,uint64_t tech)const{return research_.projects(character,tech);}
    bool license(const InstanceBinding&,uint64_t project,uint64_t tech,uint64_t member,bool enable);
    bool unlocked(uint64_t project,uint64_t tech,uint64_t character)const;
    using Factory=business::industry::production::JobView;
    std::optional<gamekit::production::ProductionJob> start_job(const InstanceBinding&,uint64_t facility,
                                                               uint64_t project=0,uint64_t tech=0,
                                                               business::industry::production::Block* reason=nullptr);
    bool advance_job(uint64_t facility,uint64_t period);
    std::optional<Factory> jobs(uint64_t facility)const;
    bool finish_job(const InstanceBinding&,uint64_t facility,uint64_t job,uint64_t revision,bool cancel=false,
                    business::industry::production::Block* reason=nullptr);
    using Venue=business::civilization::city_services::Venue;
    using Visit=business::civilization::city_services::Request;
    using VisitResult=business::civilization::city_services::ServicePlan;
    bool publish_venue(Venue);
    std::vector<business::civilization::city_services::ServiceView> venues(const InstanceBinding&)const;
    std::optional<business::civilization::city_services::ServiceView> venue(const InstanceBinding&,
        uint64_t venue,uint64_t session=0)const;
    bool reserve(const InstanceBinding&,uint64_t venue,uint64_t duration);
    std::optional<VisitResult> visit(const InstanceBinding&,Visit);
    using Target=business::community::warfare::Target;
    using Contest=business::community::warfare::ContestView;
    std::optional<Contest> contest(uint64_t planet,uint64_t post)const;
    std::optional<Contest> active_contest(uint64_t player)const{return warfare_.active_for(player);}
    // 同场驾驶员可在太空拦截，首位为进攻方、次位为星主。登陆后用相同目标和轮次继续地面战。
    bool open_contest(Target,std::span<const InstanceBinding> participants);
    std::optional<Incident> incident(uint64_t response_id)const;
    // 太空港单人艇按角色分配。星主登艇时开通本星航段，参战者各自确认登陆。
    static constexpr uint64_t patrol_id(uint64_t character){return (1ULL<<60)|character;}
    auto patrol(uint64_t character)const{return ship(patrol_id(character));}
    bool board_patrol(const InstanceBinding&);
    uint64_t invasion_round(uint64_t planet)const{return law_enforcement_.next_incident(planet);}
    bool can_invade(uint64_t attacker,uint64_t planet)const;
    bool withdraw_invasion(const InstanceBinding&,uint64_t response);
    using Relocation=business::industry::planetary_engineering::Relocation;
    using EngineeringRequest=business::industry::planetary_engineering::Request;
    using EngineeringProject=business::industry::planetary_engineering::ProjectView;
    using Encounter=business::industry::planetary_engineering::Encounter;
    std::vector<Encounter> encounters(const EngineeringRequest&)const;
    std::optional<EngineeringProject> preview_engineering(const InstanceBinding&,EngineeringRequest)const;
    std::optional<EngineeringProject> start_engineering(const InstanceBinding&,const EngineeringProject&);
    std::optional<EngineeringProject> engineering(uint64_t id)const;
    std::optional<EngineeringProject> active_engineering(uint64_t planet)const{
        return planetary_engineering_.active(planet);
    }
    bool pause_engineering(const InstanceBinding&,uint64_t id,bool paused);
    bool cancel_engineering(const InstanceBinding&,uint64_t id);
    bool advance_engineering(uint64_t id);
    using OfflineReport=business::civilization::offline::OfflineReport;
    using CareAction=business::civilization::offline::Action;
    std::optional<OfflineReport> offline_report(const InstanceBinding&)const;
    std::vector<business::civilization::offline::Delegation> production_care(const InstanceBinding&)const;
    bool authorize_care(const InstanceBinding&,uint64_t planet,uint64_t agent,CareAction,uint64_t expires_ms);
    bool manage_job(const InstanceBinding&,uint64_t facility,uint64_t period);
private:
    friend class GameHost;
    uint64_t checkpoint_revision_=0;
    YAML::Node save()const;
    bool restore(const YAML::Node& snapshot);
    GameHost& host_;
    business::industry::planetary_engineering::Service planetary_engineering_;
    business::civilization::offline::Service offline_;
    void schedule_boss();
    void prepare_battles();
    void settle_defeat(InstanceAddress,uint64_t victor,uint64_t defeated,uint64_t response);
    bool record_defeat(Target,uint64_t fact,const InstanceBinding& victor,const InstanceBinding& defeated);
    void collect_encounters(InstanceAddress);
    bool catch_up(uint64_t character);
    bool valid_engine(const EngineeringRequest&)const;
    std::optional<std::vector<Relocation>> relocations(const EngineeringRequest&)const;
    bool has_planet_assets(uint64_t planet)const;
    business::industry::production::Service production_;
    business::community::warfare::Service warfare_;
    business::civilization::city_services::Service city_services_;
    business::civilization::commerce::Service commerce_;
    business::civilization::research::Service research_;
    business::civilization::population::Service population_;
    business::industry::supply_networks::Service supply_networks_;
    business::expedition::world_events::Service world_events_;
    const class SurfaceScene* managed_surface(const InstanceBinding&)const;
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
