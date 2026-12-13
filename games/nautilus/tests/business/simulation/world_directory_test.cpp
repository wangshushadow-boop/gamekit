#include "nautilus/business/simulation/world_directory.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace nautilus;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

static void check_star_chart(){
    WorldDirectory directory;
    CHECK(directory.add(UniverseRecord{1,42,{8,9,-5,6,7}}));
    CHECK(directory.add(UniverseRecord{2,43}));
    CHECK(directory.universes().at(2).galaxy.id==2);
    CHECK(directory.universes().at(2).galaxy.black_hole_id==2);
    const auto initial=directory.revision();
    CHECK(!directory.add(UniverseRecord{1,43}));
    CHECK(!directory.add(UniverseRecord{3,43,{8,10}}));
    CHECK(!directory.add(UniverseRecord{3,43,{10,9}}));
    CHECK(!directory.add(UniverseRecord{3,43,{0,10}}));
    CHECK(!directory.add(UniverseRecord{3,43,{10,UINT64_MAX}}));
    CHECK(!directory.add(PlanetRecord{7,21,1,true,true}));
    CHECK(!directory.place_planet(7,{1}));
    CHECK(directory.revision()==initial);

    CHECK(directory.add(PlanetRecord{7,21,1}));
    CHECK(!directory.lookup_destination(1,7,0));
    CHECK(!directory.place_planet(7,{3}));
    const PlanetPlacement at{1,-90,20,40};
    CHECK(directory.place_planet(7,at));
    auto planet=directory.lookup_destination(1,7,0);
    CHECK(planet&&planet->placement==at&&planet->galaxy==directory.universes().at(1).galaxy);
    CHECK(planet->planet_id==7&&planet->seed==21&&planet->planet_type_id==1&&!planet->instance_id);
    CHECK(!directory.lookup_destination(1,0,0)&&!directory.lookup_destination(1,7,7));
    CHECK(!directory.lookup_destination(2,7,0)&&!directory.lookup_destination(0,7,0));
    CHECK(directory.place_planet(7,at)&&directory.revision()==planet->revision);
    CHECK(directory.place_planet(7,{1,-91,20,40}));
    CHECK(planet->placement==at&&directory.lookup_destination(1,7,0)->placement->x==-91);
    CHECK(directory.revision()==planet->revision+1);
    CHECK(!directory.remove_universe(1)&&!directory.remove_planet(7));
    CHECK(directory.unplace_planet(7)&&directory.remove_planet(7)&&directory.remove_universe(1));
}

static void check_mounts(){
    WorldDirectory directory;
    CHECK(directory.add(UniverseRecord{1,42})&&directory.add(UniverseRecord{2,43}));
    CHECK(directory.add(PlanetRecord{7,21,1})&&directory.place_planet(7,{1,99}));
    CHECK(directory.add(SceneDefinition{10,SceneKind::surface,true}));
    CHECK(directory.add(InstanceRecord{11,10,SurfaceInstanceData{}}));
    CHECK(directory.add(InstanceRecord{12,10,SurfaceInstanceData{}}));
    const auto revision=directory.revision();
    CHECK(!directory.mount(11,{1,7},[&]{
        CHECK(directory.valid_address({1,11}));
        return false;
    }));
    CHECK(!directory.valid_address({1,11}));
    try{
        directory.mount(11,{1,7},[]()->bool{throw std::runtime_error("激活失败");});
        CHECK(false);
    }catch(const std::runtime_error&){}
    CHECK(!directory.mount(11,{2,7})&&!directory.mount(11,{1,8})&&!directory.mount(11,{1}));
    CHECK(!directory.mount(13,{1,7})&&!directory.mount(11,{3,7}));
    CHECK(!directory.lookup_destination(1,0,11)&&directory.revision()==revision);
    CHECK(directory.mount(11,{1,7})&&directory.revision()==revision+1);
    const auto entry=directory.lookup_destination(1,0,11);
    CHECK(entry&&entry->instance_id==11&&entry->planet_id==7&&!entry->public_access);
    CHECK(!directory.lookup_destination(2,0,11));
    CHECK(!directory.mount(11,{1,7},[]{CHECK(false);return true;}));
    CHECK(!directory.mount(12,{1,7})&&!directory.place_planet(7,{2}));
    CHECK(!directory.unplace_planet(7)&&!directory.remove_instance(11)&&!directory.remove_definition(10));
    CHECK(directory.lookup_destination(1,0,11)==entry);
    CHECK(directory.set_spawn(1,11)&&directory.unmount(11)&&!directory.spawn(1));
    CHECK(!directory.lookup_destination(1,0,11));

    CHECK(directory.add(PlanetRecord{8,21,1,true})&&directory.place_planet(8,{1,200}));
    CHECK(directory.mount(11,{1,8})&&directory.mount(12,{1,8}));
    CHECK(directory.lookup_destination(1,0,11)->public_access);
    CHECK(directory.lookup_destination(1,8,0)->instance_id==0);
    CHECK(directory.add(SceneDefinition{20,SceneKind::space}));
    CHECK(directory.add(InstanceRecord{21,20,{}})&&directory.mount(21,{1}));
    const auto space=directory.lookup_destination(1,0,21);
    CHECK(space&&!space->placement&&!space->planet_id&&space->public_access);
}

static void check_ownership_and_restore(){
    WorldDirectory directory;
    CHECK(directory.add(UniverseRecord{1})&&directory.add(PlanetRecord{7,21,1}));
    CHECK(directory.place_planet(7,{1,500}));
    CHECK(directory.add(PlayerRecord{1,"a"})&&directory.add(PlayerRecord{2,"b"}));
    CHECK(directory.own_planet(7,1)&&directory.set_home(1,7));
    const auto owned=directory.lookup_destination(1,7,0);
    CHECK(owned&&owned->owner_id==1);
    CHECK(!directory.own_planet(7,2)&&!directory.transfer_planet(7,2,1));
    CHECK(directory.lookup_destination(1,7,0)==owned);
    CHECK(directory.transfer_planet(7,1,2)&&!directory.home(1));
    CHECK(directory.lookup_destination(1,7,0)->owner_id==2);
    CHECK(directory.release_planet(7));
    const auto saved=directory.lookup_destination(1,7,0);
    CHECK(saved&&!saved->owner_id&&saved->abandoned&&saved->revision==owned->revision+2);
    WorldDirectory restored;
    CHECK(restored.add(directory.universes().at(1))&&restored.add(directory.planets().at(7)));
    CHECK(restored.place_planet(7,*saved->placement));
    const auto minimum=restored.revision();
    CHECK(!restored.restore_revision(minimum-1)&&!restored.restore_revision(UINT64_MAX));
    CHECK(restored.revision()==minimum&&restored.restore_revision(saved->revision));
    CHECK(restored.lookup_destination(1,7,0)==saved);
}

int main(){
    check_star_chart();
    check_mounts();
    check_ownership_and_restore();
}
