// Host-side check for the platform independent part of the engine.
// Loads the real map, drives the car for a simulated minute, and verifies the
// invariants the renderer relies on. Built with g++, not part of the APK.
//
//   g++ -std=c++17 -O2 -Wall -Wextra app/src/main/cpp/core_map.cpp
//       app/src/main/cpp/core_game.cpp tools/host_sim.cpp -o /tmp/host_sim

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../app/src/main/cpp/core_game.h"

namespace {

int failures = 0;

void check(bool cond, const char* what) {
  std::printf("[%s] %s\n", cond ? "ok" : "FAIL", what);
  if (!cond) failures++;
}

std::vector<uint8_t> readFile(const char* path) {
  std::vector<uint8_t> out;
  FILE* f = std::fopen(path, "rb");
  if (!f) return out;
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (n > 0) {
    out.resize(static_cast<size_t>(n));
    if (std::fread(out.data(), 1, out.size(), f) != out.size()) out.clear();
  }
  std::fclose(f);
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "app/src/main/assets/map.ppmap";
  const std::vector<uint8_t> bytes = readFile(path);
  if (bytes.empty()) {
    std::printf("cannot read %s\n", path);
    return 2;
  }
  std::printf("map file: %s (%zu bytes)\n", path, bytes.size());

  pp::Game game;
  const bool loaded = game.init(bytes.data(), bytes.size());
  check(loaded, "map loads");
  if (!loaded) std::printf("load error: %s\n", game.map.lastError());

  std::printf("origin      : lat %.6f lon %.6f\n", game.map.lat0, game.map.lon0);
  std::printf("bounds      : x %.1f..%.1f  z %.1f..%.1f\n",
              game.map.minX, game.map.maxX, game.map.minZ, game.map.maxZ);
  std::printf("roads       : %zu (%zu points)\n", game.map.roads.size(), game.map.roadPts.size());
  std::printf("buildings   : %zu (%zu points)\n", game.map.buildings.size(), game.map.buildPts.size());
  std::printf("water polys : %zu\n", game.map.waters.size());
  std::printf("traffic     : %zu cars\n", game.traffic.size());

  check(game.map.roads.size() > 2000, "real road count");
  check(game.map.buildings.size() > 5000, "real building count");
  check(!game.map.waters.empty(), "river polygons present");
  check(game.traffic.size() >= 36, "traffic spawned");

  // Spawn point must sit on a real street.
  float rx = 0, rz = 0, rh = 0;
  check(game.map.nearestRoadPoint(game.px, game.pz, 30.0f, &rx, &rz, &rh),
        "player spawn is within 30 m of a road");
  std::printf("spawn       : %.1f, %.1f heading %.2f rad\n", game.px, game.pz, game.heading);

  // Central Market, as a landmark sanity check (real coordinates).
  float cmx = 0, cmz = 0;
  game.worldFromLatLon(11.5696, 104.9210, &cmx, &cmz);
  std::printf("central mkt : %.1f, %.1f (world m from origin)\n", cmx, cmz);
  check(std::hypot(cmx, cmz) > 100.0f && std::hypot(cmx, cmz) < 4000.0f,
        "Central Market lands inside the mapped area");

  // Drive: full throttle with a slow steering sweep for 60 simulated seconds.
  pp::InputState in;
  float maxSpeed = 0, speedSum = 0;
  int frames = 0;
  bool finite = true;
  float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
  for (int i = 0; i < 3600; i++) {
    in.throttle = 0.85f;
    in.brake = 0.0f;
    in.steer = std::sin(i * 0.013f) * 0.55f;
    game.update(1.0f / 60.0f, in);
    frames++;
    if (!std::isfinite(game.px) || !std::isfinite(game.pz) || !std::isfinite(game.heading) ||
        !std::isfinite(game.speed)) {
      finite = false;
      break;
    }
    maxSpeed = std::max(maxSpeed, game.speed);
    speedSum += game.speed;
    minX = std::min(minX, game.px); maxX = std::max(maxX, game.px);
    minZ = std::min(minZ, game.pz); maxZ = std::max(maxZ, game.pz);
    if ((i % 900) == 0) {
      std::printf("  t=%5.1fs pos=(%8.1f,%8.1f) speed=%5.1f km/h cam=(%.1f,%.1f,%.1f)\n",
                  i / 60.0f, game.px, game.pz, game.speedKmh(), game.camX, game.camY, game.camZ);
    }
  }
  std::printf("drove       : %.0f m, max %.0f km/h, mean %.0f km/h\n",
              game.distanceDriven, maxSpeed * 3.6f, (speedSum / frames) * 3.6f);
  std::printf("extent      : x %.0f..%.0f  z %.0f..%.0f\n", minX, maxX, minZ, maxZ);

  check(finite, "state stays finite while driving");
  check(game.distanceDriven > 200.0f, "car actually moved");
  check(maxSpeed > 8.0f, "car reaches driving speed");
  check(game.px >= game.map.minX && game.px <= game.map.maxX &&
        game.pz >= game.map.minZ && game.pz <= game.map.maxZ, "car stays inside the map");
  check(std::isfinite(game.camX) && std::isfinite(game.camY) && std::isfinite(game.camZ),
        "camera state finite");

  // Traffic must stay on the map and finite too.
  bool trafficOk = true;
  for (const pp::TrafficCar& c : game.traffic) {
    if (!std::isfinite(c.x) || !std::isfinite(c.z) || !std::isfinite(c.heading)) trafficOk = false;
    if (c.x < game.map.minX - 5 || c.x > game.map.maxX + 5) trafficOk = false;
    if (c.z < game.map.minZ - 5 || c.z > game.map.maxZ + 5) trafficOk = false;
  }
  check(trafficOk, "traffic stays inside the map and finite");

  // Collision: park the car inside the Central Market footprint and step once;
  // it must be pushed out, not left inside the walls.
  uint32_t insideBuilding = 0xFFFFFFFFu;
  for (size_t i = 0; i < game.map.buildings.size(); i++) {
    const pp::Building& b = game.map.buildings[i];
    if (b.height < 8.0f || b.ptCount < 4) continue;
    const pp::RoadPt& p = game.map.buildPts[b.firstPt];
    float cx = 0, cz = 0;
    for (uint32_t k = 0; k < b.ptCount; k++) {
      cx += game.map.buildPts[b.firstPt + k].x;
      cz += game.map.buildPts[b.firstPt + k].z;
    }
    cx /= b.ptCount;
    cz /= b.ptCount;
    (void)p;
    if (std::fabs(cx) < 900.0f && std::fabs(cz) < 900.0f) { insideBuilding = static_cast<uint32_t>(i); break; }
  }
  check(insideBuilding != 0xFFFFFFFFu, "found a building near the spawn for the collision test");
  if (insideBuilding != 0xFFFFFFFFu) {
    const pp::Building& b = game.map.buildings[insideBuilding];
    float cx = 0, cz = 0;
    for (uint32_t k = 0; k < b.ptCount; k++) {
      cx += game.map.buildPts[b.firstPt + k].x;
      cz += game.map.buildPts[b.firstPt + k].z;
    }
    cx /= b.ptCount;
    cz /= b.ptCount;
    game.resetPlayer(cx, cz, 0.0f);
    pp::InputState still;
    game.update(1.0f / 60.0f, still);
    const bool outside = !pp::pointInPolygon(game.map.buildPts, b.firstPt, b.ptCount, game.px, game.pz);
    std::printf("collision   : pushed from (%.1f,%.1f) to (%.1f,%.1f), outside=%d\n",
                cx, cz, game.px, game.pz, outside ? 1 : 0);
    check(outside, "car is pushed out of a building it was placed inside");
  }

  // Reject a truncated/garbage buffer instead of crashing.
  {
    pp::MapData bad;
    std::vector<uint8_t> junk(128, 0xAB);
    check(!bad.load(junk.data(), junk.size()), "garbage map data is rejected");
    check(!bad.load(bytes.data(), bytes.size() / 3), "truncated map data is rejected");
  }

  std::printf("\n%s (%d failure%s)\n", failures == 0 ? "ALL CHECKS PASSED" : "CHECKS FAILED",
              failures, failures == 1 ? "" : "s");
  return failures == 0 ? 0 : 1;
}
