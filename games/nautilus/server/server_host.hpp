#pragma once
namespace nautilus { class Universe; }
namespace nautilus::lan {
class Poses;
class LiveRules;
class WorldStore;
class JoltPlatform;
void request_stop(int);
void serve_planet(Universe&, Poses&, LiveRules&, const WorldStore&, const char* ip, int port);
void serve_platform(JoltPlatform&, int port);
}
