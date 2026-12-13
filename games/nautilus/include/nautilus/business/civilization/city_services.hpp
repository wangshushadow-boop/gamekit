#pragma once

#include "gamekit/reservation/reservation.hpp"
#include "nautilus/business/civilization/payments.hpp"
#include "nautilus/business/simulation/scene_travel.hpp"
#include <string_view>

namespace nautilus::business::civilization::city_services {

enum class Kind {port,market,quests,property,bank,guild,clinic,research,casino,exhibition};

struct Venue {
    uint64_t id;
    Kind kind;
    InstanceAddress address;
    uint64_t fee,rules_revision;
    bool open;
};

// 局号跨连接稳定，收费局同时用作 M11 的支付编号。费用单位为金币。
struct Request {
    uint64_t venue,session,fee,rules_revision;
    bool operator==(const Request&)const=default;
};

struct ServiceView {
    Venue venue;
    std::optional<Request> session;
    std::optional<uint64_t> result;
    std::string_view rules;
    uint64_t distinct_faces=0;
};

struct ServicePlan {
    uint64_t result;
    bool replayed;
    std::optional<payments::PaymentPlan> payment;
};

class Service {
public:
    bool publish(Venue);
    std::optional<ServiceView> view(uint64_t venue,uint64_t participant,uint64_t session=0)const;
    std::vector<ServiceView> venues(const InstanceBinding&)const;
    // 宿主复核当前绑定和主城室内实例。预约独占至到期刻度，到场结算后释放。
    bool reserve(const InstanceBinding&,simulation::scene_travel::SceneView,uint64_t venue,
                 uint64_t now,uint64_t duration);
    std::optional<ServicePlan> plan_service(const InstanceBinding&,simulation::scene_travel::SceneView,
        Request,uint64_t now,uint64_t sample,payments::Service&,uint64_t gold);
    bool references(uint64_t character)const;
    bool references_instance(uint64_t instance)const;
    bool valid_for(const payments::Service&,const std::function<bool(uint64_t)>& valid_character,
                   const std::function<bool(InstanceAddress)>& valid_interior)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Facility {
        Venue venue;
        gamekit::reservation::ReservationPool pool;
    };
    struct Session {
        Request request;
        uint64_t participant,result;
    };
    std::map<uint64_t,Facility> venues_;
    std::map<uint64_t,Session> sessions_;
};

} // namespace nautilus::business::civilization::city_services
