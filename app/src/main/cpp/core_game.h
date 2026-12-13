// Driving simulation: player car, traffic on the real road network, camera.
// No graphics: this compiles and runs on the host for testing.
#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "core_map.h"
#include "models.h"

namespace pp {

// 100 vehicle variants (see models.h); dims come from the variant table.
struct VehicleDims {
  float length;
  float width;
  float height;
};

VehicleDims vehicleDims(int variant);

struct InputState {
  float steer = 0.0f;      // -1 .. +1
  float throttle = 0.0f;   //  0 .. +1
  float brake = 0.0f;      //  0 .. +1
  bool handbrake = false;
  // On-foot controls (see Game::onFoot).
  float moveX = 0.0f;      // -1 left .. +1 right
  float moveZ = 0.0f;      // -1 back .. +1 forward
  bool run = false;
  bool jump = false;       // one frame of jump request
  bool enterCar = false;   // one frame of "get in" request
  bool exitCar = false;    // one frame of "get out" request
  bool punch = false;      // one frame of "punch" request (on foot)
  // Camera: a drag adds yaw/pitch (radians this frame), a pinch adds zoom
  // (+1 = zoom in by one full step, -1 = zoom out).
  float lookX = 0.0f, lookY = 0.0f;
  float zoom = 0.0f;
};

struct TrafficCar {
  uint32_t road = 0;
  float s = 0.0f;        // distance along the road
  float dir = 1.0f;      // +1 forward, -1 backward
  float speed = 8.0f;
  float x = 0.0f, z = 0.0f, heading = 0.0f;
  int model = 0;         // variant 0..99
  float wobble = 0.0f;
};

// A person walking along the edge of a street.
struct Pedestrian {
  uint32_t road = 0;
  float s = 0.0f;
  float dir = 1.0f;
  float speed = 1.2f;
  float x = 0.0f, z = 0.0f, heading = 0.0f;
  float phase = 0.0f;
  int variant = 0;   // 0..99, see models.h
};

// An airliner circling over the city.
struct Plane {
  float cx = 0.0f, cz = 0.0f;
  float radius = 700.0f;
  float height = 240.0f;
  float angle = 0.0f;
  float speed = 0.07f;   // radians / second
  int variant = 0;
  float x = 0.0f, z = 0.0f, heading = 0.0f, bank = 0.0f;
};

class Game {
 public:
  MapData map;

  // Player state (world metres).
  float px = 0.0f, pz = 0.0f;
  float heading = 0.0f;
  float speed = 0.0f;
  float steerSmooth = 0.0f;
  int model = 0;   // vehicle variant 0..99

  // Chase camera.
  float camX = 0.0f, camY = 8.0f, camZ = 14.0f;
  float camYaw = 0.0f;
  float camFov = 1.02f;
  // Free look: the driver can turn the view left and right, look up and down,
  // and pull the camera closer or push it away.
  float lookYaw = 0.0f;     // radians around the player
  float camPitch = 0.0f;    // radians, + looks up
  float camDist = 1.0f;     // 1.0 = normal chase distance
  float lookIdle = 0.0f;    // seconds since the last look input

  // On foot: the player walks, runs and jumps. The car stays where it was
  // parked (carX/carZ/carHeading) until the player gets in again.
  bool onFoot = false;
  float walkSpeed = 0.0f;     // m/s, for the walk animation and the camera
  float walkPhase = 0.0f;     // leg animation phase
  float jumpY = 0.0f;         // height above the ground, metres
  float jumpV = 0.0f;
  bool swimming = false;      // true while the feet are in the river or a lake
  bool inWater(float x, float z) const;
  int playerVariant = 23;     // pedestrian mesh used for the player
  float carX = 0.0f, carZ = 0.0f, carHeading = 0.0f;

  float elapsed = 0.0f;
  float timeOfDay = 16.4f;   // hours, advances as the game runs
  float distanceDriven = 0.0f;
  float fuel = 0.82f;            // 0..1, drains while driving
  float health = 1.0f;           // 0..1, GTA-style bar; hard hits take it
  float armor = 1.0f;            // 0..1, takes the damage before health
  float punchTimer = 0.0f;       // seconds left in a punch
  std::vector<TrafficCar> traffic;
  std::vector<Pedestrian> peds;
  std::vector<Plane> planes;

  bool init(const uint8_t* mapBytes, size_t size);
  void update(float dt, const InputState& in);
  void resetPlayer(float x, float z, float newHeading);
  // Get out of the car beside it, and get back in (or into the car next to
  // the player on foot). Both keep the game running: nothing is deleted.
  void exitCar();
  bool enterCar();
  // Distance from the player to the nearest car the player can get into.
  float nearestCarDistance() const;
  // Move traffic, people and planes to the current player position. Used when
  // the player is teleported (map check tool, fast travel).
  void respawnActors();
  // World metres from WGS84, using the map origin.
  void worldFromLatLon(double lat, double lon, float* x, float* z) const;

  float speedKmh() const { return speed * 3.6f; }

 private:
  struct RoadTable {
    std::vector<float> cum;   // per road: cumulative length at each point
    std::vector<float> total; // per road: total length
  } roads_;
  std::vector<uint32_t> drivableRoads_;
  // 250 m grid of drivable roads, so traffic can spawn near the player on a
  // 27 km map instead of anywhere in the city.
  std::unordered_map<uint64_t, std::vector<uint32_t>> roadCells_;
  uint32_t rng_ = 0x9E3779B9u;

  float rnd01();
  float rndRange(float lo, float hi);
  void buildRoadTable();
  void spawnTraffic(int count);
  void spawnPeds(int count);
  void spawnPlanes();
  void updatePlanes(float dt);
  bool localRoadSpot(float minD, float maxD, uint32_t* road, float* s, float* x,
                     float* z, float* heading);
  bool relocateTraffic(TrafficCar& c, float minD, float maxD);
  bool relocatePed(Pedestrian& p, float minD, float maxD);
  void updatePeds(float dt);
  void updateTraffic(float dt);
  bool cameraBlocked(float x, float z) const;
  bool sampleRoad(uint32_t road, float s, float* x, float* z, float* heading) const;
  void collidePlayer();
  void collideTraffic();
  void separateTraffic();
  void updateOnFoot(float dt, const InputState& in);
  void collideOnFoot();
};

}  // namespace pp
