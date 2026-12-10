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

  float elapsed = 0.0f;
  float timeOfDay = 16.4f;   // hours, advances as the game runs
  float distanceDriven = 0.0f;
  float fuel = 0.82f;            // 0..1, drains while driving
  std::vector<TrafficCar> traffic;
  std::vector<Pedestrian> peds;
  std::vector<Plane> planes;

  bool init(const uint8_t* mapBytes, size_t size);
  void update(float dt, const InputState& in);
  void resetPlayer(float x, float z, float newHeading);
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
};

}  // namespace pp
