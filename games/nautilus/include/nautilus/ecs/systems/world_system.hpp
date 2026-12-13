#pragma once
#include "gamekit/production/queue.hpp"
#include "gamekit/reputation/reputation.hpp"
#include "nautilus/business/expedition/exploration.hpp"
#include "nautilus/ecs/systems/spatial_system.hpp"
#include "nautilus/ecs/systems/construction_system.hpp"
#include "nautilus/ecs/systems/player_assets_system.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/rules/organizations.hpp"
#include <map>
#include <utility>
#include "nautilus/universe_types.hpp"
namespace nautilus {
// 星球内资源、植物、家园与探索状态的唯一权威；空间索引由 SpatialSystem 维护。
class WorldSystem : private ConstructionEnvironment {
public:
    WorldSystem(const Config& config,const SystemScheduler& scheduler,SpatialSystem& spatial,
        const Planet& planet,ActorWorld& actors,PlayerAssetsSystem& assets,MessageSink messages,SceneEntities entities)
        :config_(config),scheduler_(scheduler),spatial_system_(spatial),planet_(planet),actors_(actors),assets_(assets),messages_(messages),
         entities_(std::move(entities)),construction_(config,spatial,assets,*this,entities_){}
    const SceneEntities& entities()const{return entities_;}
    WorldSystem(const WorldSystem&)=delete;
    WorldSystem& operator=(const WorldSystem&)=delete;
    void initialize();
    void apply_industry_config(const IndustryConfig& next,bool validate_only);
    void set_organizations(OrganizationView snapshot){construction_.set_organizations(std::move(snapshot));}
    uint32_t permissions(const ActorRuntime& actor,uint64_t id)const noexcept{
        return construction_.permissions(actor,id);
    }
    nautilus_error upgrade_building(const ActorRuntime& actor,uint64_t id,uint64_t revision){return construction_.upgrade(actor,id,revision);}
    nautilus_error production_jobs(const ActorRuntime&,uint64_t,std::vector<nautilus_production_job>&)const;
    bool finish_production(const ActorRuntime& player,uint64_t building);
    uint32_t building_level(uint64_t id)const noexcept{return construction_.level(id);}
    nautilus_error building_access(const ActorRuntime&,uint64_t,nautilus_asset_access&,BuildingActions* actions=nullptr)const;
    nautilus_error set_building_access(const ActorRuntime& actor,uint64_t id,uint32_t scope,uint64_t revision){
        return construction_.set_access(actor,id,scope,revision);
    }
    nautilus_error grant_building_access(const ActorRuntime& actor,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
        return construction_.grant(actor,id,member,rights,revision);
    }
    bool near_shop(const ActorRuntime& actor)const{return distance(actor.pose.p,home_)<=config_.shop_reach;}
    nautilus_error facility_action(const ActorRuntime& player,uint64_t building_id,uint32_t operation,uint64_t item_id,uint32_t quantity);
    nautilus_error facility_state(const ActorRuntime& player,uint64_t building_id,nautilus_facility_state& out) const;
    nautilus_error warehouse_items(const ActorRuntime& player,uint64_t building_id,std::vector<nautilus_player_item>& out) const;
    void interact(const ActorRuntime& player);
    void plant(const ActorRuntime& player);
    uint32_t craft(const ActorRuntime& player,uint32_t kind);
    bool preview_building(const ActorRuntime& player,uint32_t kind,double rotation_rad,nautilus_building& out) const;
    uint32_t place_building(const ActorRuntime& player,uint32_t kind,double rotation_rad=0.,uint32_t scope=NAUTILUS_ASSET_PUBLIC);
    uint32_t remove_building(const ActorRuntime& player,uint64_t id=0);
    void collect_resource(const ActorRuntime& player,EntityId id,bool directional);
    void rebuild_spatial();
    void refresh_obstacles(){spatial_system_.refresh_obstacles(scenery_,resources_,construction_.buildings());}
    void advance_cooldowns(double dt,double growth);
    void update_ecology();
    auto take_surveys(){return std::exchange(surveys_,{});}
    bool water_at(Vec3 p)const;
    Vec3 rock()const noexcept{return rock_;}
    Vec3 home()const noexcept{return home_;}
    uint64_t friendship()const noexcept{return static_cast<uint64_t>(friendship_.score());}
    const auto& bushes()const noexcept{return bushes_;}
    const auto& resources()const noexcept{return resources_;}
    const auto& scenery()const noexcept{return scenery_;}
    const auto& buildings()const noexcept{return construction_.buildings();}
    nautilus_home_state home_state(const ActorRuntime& player,uint64_t planet_id,double day_fraction)const;
    nautilus_planet_state planet_state(uint32_t weather,uint32_t collection_mask=0)const;
    void capture(PlanetProgress& out)const;
    bool validate_progress(const PlanetProgress& world)const;
    bool restore_progress(const PlanetProgress& world);
private:
    const nautilus_building* reachable_facility(const ActorRuntime& player,uint64_t building_id) const;
    nautilus_error start_job_status(const ActorRuntime&,uint64_t id,const BuildingDefinition&,uint32_t rights)const;
    bool clear_building_site(Vec3 position,double radius)const override;
    bool facility_occupied(uint64_t building_id)const override;
    bool has_private_job(uint64_t building_id,uint64_t member)const override;
    void capture_facilities(PlanetProgress& out) const;
    bool restore_facilities(const PlanetProgress& world);
    // 每个设施单工位排队，已完成但未领取任务仍占队列容量；终态保留历史。
    std::map<uint64_t,gamekit::production::ProductionQueue> production_queues_;
    std::vector<FacilityJobRecord> production_history_;
    bool collective_output(uint64_t id)const;
    uint64_t next_job_id_=1;
    void gather(const ActorRuntime&,uint32_t discovery,size_t index);
    void observe(CharacterState&,uint32_t discovery);
    std::vector<business::expedition::exploration::Observation> surveys_;
    std::map<uint64_t,uint32_t> observed_;
    void init_scenery();
    double distance(Vec3 a,Vec3 b)const{return spatial_system_.distance(a,b);}
    double building_radius(uint32_t kind)const noexcept{return spatial_system_.building_radius(kind);}
    double resource_radius(uint32_t kind)const noexcept{return spatial_system_.resource_radius(kind);}
    void say(uint32_t message){messages_.say(message);}
    const Config& config_;
    const SystemScheduler& scheduler_;
    SpatialSystem& spatial_system_;
    const Planet& planet_;
    ActorWorld& actors_;
    PlayerAssetsSystem& assets_;
    MessageSink messages_;
    // 星球共享家兔好感度，上限为客户端可精确表示的安全整数。
    inline static const gamekit::reputation::Rules friendship_rules{0,9007199254740991LL};
    gamekit::reputation::Reputation friendship_{friendship_rules};
    std::vector<nautilus_bush> bushes_;
    std::vector<nautilus_resource> resources_;
    std::vector<nautilus_scenery> scenery_;
    SceneEntities entities_;
    ConstructionSystem construction_;
    std::vector<size_t> active_bushes_,active_resources_;
    Vec3 rock_{},home_{};
};
}
