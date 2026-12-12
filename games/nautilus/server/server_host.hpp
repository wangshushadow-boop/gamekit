#pragma once
namespace nautilus { class GameHost; }
namespace nautilus::lan {
class Poses;
class LiveRules;
class WorldStore;
class MovingPlatform;
void request_stop(int);
void serve_universe(GameHost&, LiveRules&, const WorldStore&, const char* ip, int port);
void serve_platform(MovingPlatform&, int port);
}
