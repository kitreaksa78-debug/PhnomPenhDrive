// Driving simulation: player car, traffic on the real road network, camera.
// No graphics: this compiles and runs on the host for testing.
#pragma once

#include <cstdint>
#include <vector>

#include "core_map.h"

namespace pp {

enum VehicleModel {
  VEH_SUV = 0, VEH_SEDAN = 1, VEH_TUKTUK = 2, VEH_MOTO = 3, VEH_PICKUP = 4,
  VEH_BUS = 5, VEH_TRUCK = 6,
  VEH_MODEL_COUNT = 7
};

struct VehicleDims {
  float length;
  float width;
  float height;
};

VehicleDims vehicleDims(int model);

struct InputState {
  float steer = 0.0f;      // -1 .. +1
  float moveY = 0.0f;      // -1 .. +1 (on-foot forward/back)
  float throttle = 0.0f;   //  0 .. +1 (gas / sprint)
  float brake = 0.0f;      //  0 .. +1
  bool handbrake = false;
  bool jump = false;
  bool enterExit = false;  // edge-triggered enter/exit vehicle
};

struct TrafficCar {
  uint32_t road = 0;
  float s = 0.0f;        // distance along the road
  float dir = 1.0f;      // +1 forward, -1 backward
  float speed = 8.0f;
  float x = 0.0f, z = 0.0f, heading = 0.0f;
  int model = VEH_SEDAN;
  int variant = 0;  // 0..99 distinct car/moto variant
  float wobble = 0.0f;
};

// A person walking along the edge of a street.
struct Pedestrian {
  uint32_t road = 0;
  float s = 0.0f;
  float dir = 1.0f;
  float sideSign = 1.0f;
  float speed = 1.2f;
  float x = 0.0f, z = 0.0f, heading = 0.0f;
  float phase = 0.0f;
  int look = 0;   // 0 = front sprite, 1 = back sprite base
  int variant = 0; // 0..99 distinct human variant
  bool running = false;
};

struct Airplane {
  float x = 0.0f, y = 160.0f, z = 0.0f;
  float heading = 0.0f, bank = 0.0f;
  float orbitR = 900.0f, orbitAngle = 0.0f, omega = 0.045f;
  float centerX = 0.0f, centerZ = 0.0f;
};

class Game {
 public:
  MapData map;

  // Player state (world metres).
  bool onFoot = true;
  bool swimming = false;
  float px = 0.0f, py = 0.0f, pz = 0.0f;
  float heading = 0.0f;
  float speed = 0.0f;
  float walkPhase = 0.0f;
  float jumpVel = 0.0f;
  float steerSmooth = 0.0f;

  // Player's parked/active vehicle.
  int model = VEH_TUKTUK;
  float carX = 0.0f, carZ = 0.0f, carHeading = 0.0f;

  // GTA-style player stats.
  float health = 1.0f;
  float armor = 0.85f;
  int money = 45280;
  int wantedStars = 2;

  // Chase camera.
  float camX = 0.0f, camY = 8.0f, camZ = 14.0f;
  float camYaw = 0.0f;
  float camFov = 1.02f;

  float elapsed = 0.0f;
  float timeOfDay = 14.42f;   // hours, advances as the game runs
  float distanceDriven = 0.0f;
  float fuel = 0.82f;            // 0..1, drains while driving
  int playerVariant = 0;
  std::vector<TrafficCar> traffic;
  std::vector<Pedestrian> peds;
  std::vector<Airplane> planes;

  bool init(const uint8_t* mapBytes, size_t size);
  void update(float dt, const InputState& in);
  void resetPlayer(float x, float z, float newHeading);
  // World metres from WGS84, using the map origin.
  void worldFromLatLon(double lat, double lon, float* x, float* z) const;

  float speedKmh() const { return speed * 3.6f; }
  bool nearVehicle(float maxDist = 6.0f) const;

 private:
  struct RoadTable {
    std::vector<float> cum;   // per road: cumulative length at each point
    std::vector<float> total; // per road: total length
  } roads_;
  std::vector<uint32_t> drivableRoads_;
  uint32_t rng_ = 0x9E3779B9u;

  float rnd01();
  float rndRange(float lo, float hi);
  void buildRoadTable();
  void spawnTraffic(int count);
  void spawnPeds(int count);
  bool relocateTraffic(TrafficCar& c, float minD, float maxD);
  bool relocatePed(Pedestrian& p, float minD, float maxD);
  void updatePeds(float dt);
  void updateTraffic(float dt);
  bool cameraBlocked(float x, float z) const;
  bool sampleRoad(uint32_t road, float s, float* x, float* z, float* heading) const;
  void collidePlayer();
  void collideTraffic();
};

}  // namespace pp
