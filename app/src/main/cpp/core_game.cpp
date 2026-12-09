#include "core_game.h"

#include <algorithm>
#include <cmath>

#include "core_math.h"

namespace pp {

VehicleDims vehicleDims(int model) {
  switch (model) {
    case VEH_SEDAN: return {4.85f, 1.84f, 1.46f};
    case VEH_TUKTUK: return {3.10f, 1.45f, 1.85f};
    case VEH_MOTO: return {2.00f, 0.78f, 1.62f};
    case VEH_PICKUP: return {5.35f, 1.92f, 1.86f};
    case VEH_BUS: return {10.60f, 2.48f, 3.20f};
    case VEH_TRUCK: return {7.80f, 2.42f, 3.30f};
    case VEH_SUV:
    default: return {4.90f, 1.90f, 1.72f};
  }
}

bool Game::init(const uint8_t* mapBytes, size_t size) {
  if (!map.load(mapBytes, size)) return false;
  buildRoadTable();

  float x = 0, z = 0, h = 0;
  if (!map.nearestRoadPoint(0, 0, 900.0f, &x, &z, &h)) {
    if (map.roadPts.empty()) return false;
    x = map.roadPts[0].x;
    z = map.roadPts[0].z;
  }

  // Start on the busiest avenue in the map, so the city is around the player.
  {
    int best = -1;
    for (size_t ri = 0; ri < map.roads.size(); ri++) {
      const Road& rd = map.roads[ri];
      if (rd.cls > ROAD_SECONDARY || rd.ptCount < 2) continue;
      for (uint32_t k = 0; k + 1 < rd.ptCount; k += 3) {
        const RoadPt& p = map.roadPts[rd.firstPt + k];
        // Stay near the middle of the mapped area: the edges fade into empty land.
        if (std::fabs(p.x) > 1500.0f || std::fabs(p.z) > 1500.0f) continue;
        int count = 0;
        map.grid.query(p.x, p.z, 55.0f, [&](uint32_t b) {
          const Building& bd = map.buildings[b];
          for (uint32_t j = 0; j < bd.ptCount; j += 2) {
            const RoadPt& v = map.buildPts[bd.firstPt + j];
            const float dx = v.x - p.x, dz = v.z - p.z;
            if (dx * dx + dz * dz < 55.0f * 55.0f) {
              count++;
              break;
            }
          }
        });
        if (count > best) {
          best = count;
          x = p.x;
          z = p.z;
          const RoadPt& q = map.roadPts[rd.firstPt + k + 1];
          const float dx = q.x - p.x, dz = q.z - p.z;
          if (dx * dx + dz * dz > 0.04f) h = std::atan2(dx, dz);
        }
      }
    }
  }
  resetPlayer(x, z, h);
  spawnTraffic(120);   // after the player, so traffic can keep clear of it
  planes.clear();
  planes.push_back({0, 140.0f, 0, 0, -0.16f, 820.0f, 0.2f,  0.048f, 0.0f, 0.0f});
  planes.push_back({0, 185.0f, 0, 0,  0.14f, 1150.0f, 2.3f, -0.036f, 250.0f, -180.0f});
  planes.push_back({0, 230.0f, 0, 0, -0.12f, 1480.0f, 4.4f,  0.030f, -300.0f, 240.0f});
  spawnPeds(420);
  return true;
}

void Game::worldFromLatLon(double lat, double lon, float* x, float* z) const {
  const double mPerDegLat = 110574.0;
  const double mPerDegLon = 111320.0 * std::cos(map.lat0 * 3.14159265358979323846 / 180.0);
  *x = static_cast<float>((lon - map.lon0) * mPerDegLon);
  *z = static_cast<float>((map.lat0 - lat) * mPerDegLat);
}

void Game::resetPlayer(float x, float z, float newHeading) {
  onFoot = false;
  px = x;
  py = 0.0f;
  pz = z;
  heading = newHeading;
  carX = x;
  carZ = z;
  carHeading = newHeading;
  speed = 0.0f;
  walkPhase = 0.0f;
  jumpVel = 0.0f;
  steerSmooth = 0.0f;
  camYaw = newHeading;
  const float back = 13.0f;
  camX = x - std::sin(newHeading) * back;
  camZ = z - std::cos(newHeading) * back;
  camY = 7.2f;
}

float Game::rnd01() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return static_cast<float>((rng_ >> 8) & 0xFFFFFF) / 16777215.0f;
}

float Game::rndRange(float lo, float hi) { return lo + (hi - lo) * rnd01(); }

void Game::buildRoadTable() {
  roads_.cum.clear();
  roads_.total.assign(map.roads.size(), 0.0f);
  drivableRoads_.clear();
  for (size_t ri = 0; ri < map.roads.size(); ri++) {
    const Road& rd = map.roads[ri];
    float acc = 0.0f;
    for (uint32_t k = 0; k < rd.ptCount; k++) {
      if (k > 0) {
        const RoadPt& a = map.roadPts[rd.firstPt + k - 1];
        const RoadPt& b = map.roadPts[rd.firstPt + k];
        acc += std::hypot(b.x - a.x, b.z - a.z);
      }
      roads_.cum.push_back(acc);
    }
    roads_.total[ri] = acc;
    if (map.drivable(rd.cls) && acc > 40.0f) drivableRoads_.push_back(static_cast<uint32_t>(ri));
  }
}

bool Game::sampleRoad(uint32_t road, float s, float* x, float* z, float* outHeading) const {
  const Road& rd = map.roads[road];
  if (rd.ptCount < 2) return false;
  // Binary search inside this road's cumulative table.
  const size_t base = rd.firstPt;
  size_t lo = 0, hi = rd.ptCount - 1;
  while (lo + 1 < hi) {
    const size_t mid = (lo + hi) / 2;
    if (roads_.cum[base + mid] <= s) lo = mid; else hi = mid;
  }
  const RoadPt& a = map.roadPts[base + lo];
  const RoadPt& b = map.roadPts[base + hi];
  const float segLen = std::hypot(b.x - a.x, b.z - a.z);
  float t = 0.0f;
  if (segLen > 1e-4f) t = clampf((s - roads_.cum[base + lo]) / segLen, 0.0f, 1.0f);
  *x = a.x + (b.x - a.x) * t;
  *z = a.z + (b.z - a.z) * t;
  *outHeading = std::atan2(b.x - a.x, b.z - a.z);
  return true;
}

void Game::spawnTraffic(int count) {
  traffic.clear();
  if (drivableRoads_.empty()) return;
  traffic.reserve(static_cast<size_t>(count));
  for (int i = 0; i < count; i++) {
    TrafficCar c;
    c.road = drivableRoads_[static_cast<size_t>(rnd01() * drivableRoads_.size()) % drivableRoads_.size()];
    const float len = roads_.total[c.road];
    c.s = rndRange(0.0f, len);
    c.dir = rnd01() < 0.5f ? -1.0f : 1.0f;
    c.speed = rndRange(6.0f, 14.0f);
    c.variant = static_cast<int>(rnd01() * 99.99f) % 100;
    if (c.variant >= 60) {
      c.model = VEH_MOTO;
    } else {
      static const int kBaseModels[12] = {
          VEH_SEDAN, VEH_SUV, VEH_SEDAN, VEH_SEDAN,
          VEH_PICKUP, VEH_TUKTUK, VEH_SEDAN, VEH_SUV,
          VEH_SEDAN, VEH_SEDAN, VEH_BUS, VEH_TRUCK};
      c.model = kBaseModels[c.variant % 12];
    }
    c.wobble = rndRange(0.0f, 6.2831f);
    float sx = 0, sz = 0, sh = 0;
    if (sampleRoad(c.road, c.s, &sx, &sz, &sh)) {
      const float wanted = c.dir > 0 ? sh : sh + 3.14159265f;
      const float laneOff = std::min(map.roadWidth(map.roads[c.road].cls) * 0.24f, 3.0f);
      c.x = sx - std::cos(wanted) * laneOff;
      c.z = sz + std::sin(wanted) * laneOff;
      c.heading = wanted;
      const float dxp = sx - px, dzp = sz - pz;
      if (dxp * dxp + dzp * dzp < 35.0f * 35.0f) continue;   // too close to the player
    }
    traffic.push_back(c);
  }
}

void Game::updateTraffic(float dt) {
  for (size_t idx = 0; idx < traffic.size(); idx++) {
    TrafficCar& c = traffic[idx];
    const float len = roads_.total[c.road];
    if (len < 1.0f) continue;

    // Smoothly yield to the player and to traffic ahead on the same lane (no sudden teleports).
    const float dpx = c.x - px, dpz = c.z - pz;
    const float dp2 = dpx * dpx + dpz * dpz;
    float yieldFactor = 1.0f;
    if (dp2 < 8.5f * 8.5f) yieldFactor = 0.0f;
    else if (dp2 < 16.0f * 16.0f) yieldFactor = 0.35f;

    for (size_t j = 0; j < traffic.size(); j++) {
      if (j == idx) continue;
      const TrafficCar& o = traffic[j];
      if (o.road == c.road && o.dir == c.dir) {
        const float ds = (o.s - c.s) * c.dir;
        if (ds > 0.0f && ds < 10.5f) {
          yieldFactor = std::min(yieldFactor, ds < 6.0f ? 0.0f : 0.35f);
        }
      }
    }

    c.s += c.speed * yieldFactor * dt * c.dir;
    if (c.s > len || c.s < 0.0f) {
      if (dp2 > 85.0f * 85.0f && relocateTraffic(c, 100.0f, 320.0f)) continue;
      if (c.s > len) { c.s = len; c.dir = -1.0f; }
      if (c.s < 0.0f) { c.s = 0.0f; c.dir = 1.0f; }
    }

    float hx = 0;
    float targetX = c.x, targetZ = c.z;
    if (!sampleRoad(c.road, c.s, &targetX, &targetZ, &hx)) continue;
    const float wanted = c.dir > 0 ? hx : hx + 3.14159265f;
    const float laneOff = std::min(map.roadWidth(map.roads[c.road].cls) * 0.24f, 3.0f);
    targetX -= std::cos(wanted) * laneOff;
    targetZ += std::sin(wanted) * laneOff;

    // Smoothly blend position & heading so cars never snap sideways across lanes.
    const float blend = clampf(dt * 8.0f, 0.0f, 1.0f);
    const float jumpD2 = (targetX - c.x) * (targetX - c.x) + (targetZ - c.z) * (targetZ - c.z);
    if (jumpD2 < 9.0f * 9.0f) {
      c.x = targetX;
      c.z = targetZ;
    } else {
      c.x += (targetX - c.x) * blend;
      c.z += (targetZ - c.z) * blend;
    }
    c.heading += angleDelta(c.heading, wanted) * clampf(dt * 6.0f, 0.0f, 1.0f);
    c.wobble += dt;

    // Only relocate cars that are genuinely far off-screen.
    if (dp2 > 420.0f * 420.0f) {
      relocateTraffic(c, 90.0f, 310.0f);
    }
  }
}

bool Game::cameraBlocked(float x, float z) const {
  bool hit = false;
  map.grid.query(x, z, 3.0f, [&](uint32_t i) {
    if (hit) return;
    float dx = 0, dz = 0;
    if (pushCircleOutOfPolygon(map, map.buildings[i], x, z, 1.3f, &dx, &dz)) hit = true;
  });
  return hit;
}

void Game::spawnPeds(int count) {
  peds.clear();
  if (drivableRoads_.empty()) return;
  for (int i = 0; i < count; i++) {
    for (int attempt = 0; attempt < 6; attempt++) {
      Pedestrian p;
      p.road = drivableRoads_[static_cast<size_t>(rnd01() * (drivableRoads_.size() - 1))];
      const float len = roads_.total[p.road];
      if (len < 12.0f) continue;
      p.s = rnd01() * len;
      p.dir = rnd01() < 0.5f ? 1.0f : -1.0f;
      p.sideSign = rnd01() < 0.5f ? 1.0f : -1.0f;
      p.speed = 0.9f + rnd01() * 0.8f;
      p.phase = rnd01() * 6.2831f;
      p.look = rnd01() < 0.5f ? 0 : 1;
      p.variant = static_cast<int>(rnd01() * 99.99f) % 100;
      p.running = (rnd01() < 0.16f);
      if (p.running) p.speed = 2.6f + rnd01() * 1.1f;
      float x = 0, z = 0, h = 0;
      if (!sampleRoad(p.road, p.s, &x, &z, &h)) continue;
      const Road& rd = map.roads[p.road];
      const float side = p.sideSign * (map.roadWidth(rd.cls) * 0.5f + 0.95f);
      p.x = x + std::cos(h) * side;
      p.z = z - std::sin(h) * side;
      if (map.isOnRoad(p.x, p.z, 0.35f) || map.inWater(p.x, p.z)) continue;
      p.heading = h;
      const float dxp = p.x - px, dzp = p.z - pz;
      if (dxp * dxp + dzp * dzp < 12.0f * 12.0f) continue;
      peds.push_back(p);
      break;
    }
  }
}

bool Game::relocateTraffic(TrafficCar& c, float minD, float maxD) {
  if (drivableRoads_.empty()) return false;
  for (int t = 0; t < 18; t++) {
    const uint32_t ri =
        drivableRoads_[static_cast<size_t>(rnd01() * (drivableRoads_.size() - 1))];
    const float len = roads_.total[ri];
    if (len < 40.0f) continue;
    const float s = rnd01() * len;
    float x = 0, z = 0, h = 0;
    if (!sampleRoad(ri, s, &x, &z, &h)) continue;
    const float d = std::hypot(x - px, z - pz);
    if (d < minD || d > maxD) continue;
    const float laneOff = std::min(map.roadWidth(map.roads[ri].cls) * 0.24f, 3.0f);
    c.road = ri;
    c.s = s;
    c.x = x - std::cos(h) * laneOff;
    c.z = z + std::sin(h) * laneOff;
    c.heading = h;
    c.dir = 1.0f;
    return true;
  }
  return false;
}

bool Game::relocatePed(Pedestrian& p, float minD, float maxD) {
  if (drivableRoads_.empty()) return false;
  for (int t = 0; t < 18; t++) {
    const uint32_t ri =
        drivableRoads_[static_cast<size_t>(rnd01() * (drivableRoads_.size() - 1))];
    const float len = roads_.total[ri];
    if (len < 20.0f) continue;
    const float s = rnd01() * len;
    float x = 0, z = 0, h = 0;
    if (!sampleRoad(ri, s, &x, &z, &h)) continue;
    const Road& rd = map.roads[ri];
    const float dir = rnd01() < 0.5f ? 1.0f : -1.0f;
    const float side = dir * (map.roadWidth(rd.cls) * 0.5f + 0.95f);
    const float sx = x + std::cos(h) * side;
    const float sz = z - std::sin(h) * side;
    if (map.isOnRoad(sx, sz, 0.35f) || map.inWater(sx, sz)) continue;
    const float d = std::hypot(sx - px, sz - pz);
    if (d < minD || d > maxD) continue;
    p.road = ri;
    p.s = s;
    p.dir = dir;
    p.sideSign = dir;
    p.x = sx;
    p.z = sz;
    p.heading = h + (dir > 0 ? 0.0f : 3.14159265f);
    return true;
  }
  return false;
}

void Game::updatePeds(float dt) {
  for (Pedestrian& p : peds) {
    const float len = roads_.total[p.road];
    if (len < 1.0f) continue;
    const float dpx = p.x - px, dpz = p.z - pz;
    const float far2 = dpx * dpx + dpz * dpz;
    if (far2 > 300.0f * 300.0f) {
      relocatePed(p, 35.0f, 250.0f);
      continue;
    }
    // Pause gently if the player's vehicle is right next to them.
    const float pace = (!onFoot && far2 < 4.5f * 4.5f) ? 0.0f : 1.0f;
    float nextS = p.s + p.speed * pace * dt * p.dir;
    if (nextS > len) { nextS = len; p.dir = -1.0f; }
    if (nextS < 0.0f) { nextS = 0.0f; p.dir = 1.0f; }
    float h = 0;
    float nx = p.x, nz = p.z;
    if (!sampleRoad(p.road, nextS, &nx, &nz, &h)) continue;
    const Road& rd = map.roads[p.road];
    const float side = p.sideSign * (map.roadWidth(rd.cls) * 0.5f + 0.95f);
    nx += std::cos(h) * side;
    nz -= std::sin(h) * side;
    // Never step onto any asphalt road or intersection; turn around cleanly on sidewalk!
    if (map.isOnRoad(nx, nz, 0.25f) || map.inWater(nx, nz)) {
      p.dir = -p.dir;
      continue;
    }
    map.grid.query(nx, nz, 3.0f, [&](uint32_t bIdx) {
      float dx = 0, dz = 0;
      if (pushCircleOutOfPolygon(map, map.buildings[bIdx], nx, nz, 0.55f, &dx, &dz)) {
        nx += dx;
        nz += dz;
      }
    });
    if (map.isOnRoad(nx, nz, 0.20f)) {
      p.dir = -p.dir;
      continue;
    }
    p.s = nextS;
    p.x = nx;
    p.z = nz;
    p.heading = h + (p.dir > 0 ? 0.0f : 3.14159265f);
    if (pace > 0.0f) p.phase += dt * (2.0f + p.speed * 2.5f);
  }
}

// Simple car-to-car bumping: the player is pushed out and loses speed.
void Game::collideTraffic() {
  const VehicleDims pd = vehicleDims(model);
  for (TrafficCar& c : traffic) {
    const VehicleDims d = vehicleDims(c.model);
    const float dx = px - c.x, dz = pz - c.z;
    const float minD = (pd.length + d.length) * 0.28f + 0.30f;
    const float d2 = dx * dx + dz * dz;
    if (d2 > minD * minD || d2 < 1e-4f) continue;
    const float dd = std::sqrt(d2);
    // Cap separation impulse so cars never shoot out or launch on overlap.
    const float push = std::min(minD - dd, 0.75f);
    px += (dx / dd) * push * 0.65f;
    pz += (dz / dd) * push * 0.65f;
    speed *= 0.72f;
  }
}

bool Game::nearVehicle(float maxDist) const {
  if (!onFoot) return true;
  const float maxD2 = maxDist * maxDist;
  const float dCar2 = (px - carX) * (px - carX) + (pz - carZ) * (pz - carZ);
  if (dCar2 <= maxD2) return true;
  for (size_t i = 0; i < traffic.size(); i++) {
    const float dx = px - traffic[i].x;
    const float dz = pz - traffic[i].z;
    if (dx * dx + dz * dz <= maxD2) return true;
  }
  return false;
}

void Game::collidePlayer() {
  const VehicleDims d = vehicleDims(model);
  const float radius = d.width * 0.5f * 0.92f;
  const float fwdX = std::sin(heading), fwdZ = std::cos(heading);
  const float offsets[3] = {-d.length * 0.30f, 0.0f, d.length * 0.30f};
  bool hit = false;
  // Two passes: resolving one wall can push the car into the next one.
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 3; i++) {
      const float ox = px + fwdX * offsets[i];
      const float oz = pz + fwdZ * offsets[i];
      map.grid.query(ox, oz, radius + 6.0f, [&](uint32_t index) {
        const Building& b = map.buildings[index];
        float dx = 0, dz = 0;
        if (pushCircleOutOfPolygon(map, b, ox, oz, radius, &dx, &dz)) {
          px += dx;
          pz += dz;
          hit = true;
        }
      });
    }
  }
  if (hit) {
    // Scraping a wall slows the car but keeps it mobile, so it can steer away
    // instead of being wedged in place.
    const float cap = 6.0f;
    if (speed > cap) speed = cap;
    if (speed < -cap) speed = -cap;
  }
  // Keep the car on the mapped area.
  px = clampf(px, map.minX - 650.0f, map.maxX + 120.0f);
  pz = clampf(pz, map.minZ - 650.0f, map.maxZ + 120.0f);
}

void Game::update(float dt, const InputState& rawIn) {
  if (!std::isfinite(dt) || dt <= 0.0f) return;
  if (dt > 0.05f) dt = 0.05f;
  InputState in = rawIn;
  if (!std::isfinite(in.steer)) in.steer = 0.0f;
  if (!std::isfinite(in.moveY)) in.moveY = 0.0f;
  if (!std::isfinite(in.throttle)) in.throttle = 0.0f;
  if (!std::isfinite(in.brake)) in.brake = 0.0f;
  const float prevPx = std::isfinite(px) ? px : 0.0f;
  const float prevPz = std::isfinite(pz) ? pz : 0.0f;
  const float prevHeading = std::isfinite(heading) ? heading : 0.0f;
  elapsed += dt;

  // Enter / Exit Vehicle toggle (GTA-style).
  if (in.enterExit) {
    if (!onFoot) {
      carX = px;
      carZ = pz;
      carHeading = heading;
      px = carX - std::cos(carHeading) * 2.2f;
      pz = carZ + std::sin(carHeading) * 2.2f;
      py = 0.0f;
      speed = 0.0f;
      onFoot = true;
    } else {
      float bestD2 = 6.0f * 6.0f;
      int hijackIdx = -1;
      float dCar2 = (px - carX) * (px - carX) + (pz - carZ) * (pz - carZ);
      if (dCar2 < bestD2) {
        bestD2 = dCar2;
        hijackIdx = -2;
      }
      for (size_t i = 0; i < traffic.size(); i++) {
        float d2 = (px - traffic[i].x) * (px - traffic[i].x) +
                   (pz - traffic[i].z) * (pz - traffic[i].z);
        if (d2 < bestD2) {
          bestD2 = d2;
          hijackIdx = static_cast<int>(i);
        }
      }
      if (hijackIdx == -2) {
        px = carX;
        pz = carZ;
        heading = carHeading;
        py = 0.0f;
        onFoot = false;
      } else if (hijackIdx >= 0) {
        model = traffic[hijackIdx].model;
        px = traffic[hijackIdx].x;
        pz = traffic[hijackIdx].z;
        heading = traffic[hijackIdx].heading;
        carX = px;
        carZ = pz;
        carHeading = heading;
        py = 0.0f;
        onFoot = false;
        relocateTraffic(traffic[hijackIdx], 50.0f, 240.0f);
      }
    }
  }

  steerSmooth = approach(steerSmooth, clampf(in.steer, -1.0f, 1.0f), dt * 7.0f);

  if (onFoot) {
    heading -= steerSmooth * 2.6f * dt;
    float moveAxis = std::fabs(in.moveY) > 0.05f ? in.moveY : in.throttle;
    if (std::fabs(in.moveY) <= 0.05f && in.throttle <= 0.05f && std::fabs(in.steer) > 0.18f) {
      moveAxis = std::min(0.85f, std::fabs(in.steer) * 0.85f);
    }
    bool sprinting = (in.throttle > 0.5f && std::fabs(in.moveY) > 0.05f) ||
                     (in.throttle > 0.85f);
    swimming = map.inWater(px, pz);
    float maxWalk = swimming ? (sprinting ? 3.2f : 2.1f) : (sprinting ? 6.8f : 3.4f);
    float targetSpd = moveAxis * maxWalk;
    speed = approach(speed, targetSpd, dt * 10.0f);

    const float surfY = map.roadSurfaceY(px, pz);
    if (swimming) {
      py = approach(py, -0.78f, dt * 6.0f);
      jumpVel = 0.0f;
    } else {
      if (in.jump && py <= surfY + 0.05f) {
        jumpVel = 5.6f;
      }
      jumpVel -= 15.5f * dt;
      py += jumpVel * dt;
      if (py <= surfY) {
        py = surfY;
        jumpVel = 0.0f;
      }
    }

    const float fwdX = std::sin(heading), fwdZ = std::cos(heading);
    px += fwdX * speed * dt;
    pz += fwdZ * speed * dt;
    if (std::fabs(speed) > 0.15f) {
      walkPhase += dt * (2.5f + std::fabs(speed) * 2.2f);
    }

    // Building collision for pedestrian
    map.grid.query(px, pz, 5.0f, [&](uint32_t index) {
      float dx = 0, dz = 0;
      if (pushCircleOutOfPolygon(map, map.buildings[index], px, pz, 0.55f, &dx, &dz)) {
        px += dx;
        pz += dz;
      }
    });
    px = clampf(px, map.minX - 650.0f, map.maxX + 120.0f);
    pz = clampf(pz, map.minZ - 650.0f, map.maxZ + 120.0f);

    timeOfDay += dt * (24.0f / 1440.0f);
    if (timeOfDay >= 24.0f) timeOfDay -= 24.0f;
    updateTraffic(dt);
    updatePeds(dt);
  for (Airplane& a : planes) {
    a.orbitAngle += a.omega * dt;
    a.x = a.centerX + std::cos(a.orbitAngle) * a.orbitR;
    a.z = a.centerZ + std::sin(a.orbitAngle) * a.orbitR;
    float dir = (a.omega >= 0.0f) ? 1.0f : -1.0f;
    a.heading = std::atan2(-std::sin(a.orbitAngle) * dir, std::cos(a.orbitAngle) * dir);
    a.bank = (a.omega >= 0.0f) ? -0.18f : 0.18f;
  }

    // Close 3rd-person GTA V on-foot camera
    const float back = 2.55f;
    const float height = 1.62f + py * 0.6f;
    const float wantX = px - fwdX * back;
    const float wantZ = pz - fwdZ * back;
    const float k = clampf(dt * 7.5f, 0.0f, 1.0f);
    camX = lerpf(camX, wantX, k);
    camZ = lerpf(camZ, wantZ, k);
    camY = lerpf(camY, height, clampf(dt * 6.0f, 0.0f, 1.0f));
    for (int i = 0; i < 8 && cameraBlocked(camX, camZ); i++) {
      camX = lerpf(camX, px, 0.34f);
      camZ = lerpf(camZ, pz, 0.34f);
      camY = lerpf(camY, height + 1.4f, 0.30f);
    }
    camYaw += angleDelta(camYaw, heading) * clampf(dt * 7.5f, 0.0f, 1.0f);
    camFov = lerpf(camFov, 0.80f, clampf(dt * 4.0f, 0.0f, 1.0f));
    return;
  }

  const float maxSpeed = 46.0f;      // ~165 km/h GTA V feel
  const float maxReverse = 11.0f;
  const float accel = 13.8f;

  if (in.throttle > 0.0f) {
    speed += accel * in.throttle * (1.0f - 0.85f * clampf(speed / maxSpeed, 0.0f, 1.0f)) * dt;
  }
  if (in.brake > 0.0f) {
    if (speed > 0.4f) {
      speed -= 24.0f * in.brake * dt;
    } else {
      speed -= 7.5f * in.brake * dt;   // crisp reverse
      if (speed < -maxReverse) speed = -maxReverse;
    }
  }
  if (in.handbrake && std::fabs(speed) > 1.0f) {
    speed *= std::max(0.0f, 1.0f - 1.6f * dt);
  }
  if (in.throttle <= 0.0f && in.brake <= 0.0f) {
    const float drag = 2.8f * dt + 0.010f * std::fabs(speed) * dt;
    if (speed > 0.0f) speed = std::max(0.0f, speed - drag);
    else if (speed < 0.0f) speed = std::min(0.0f, speed + drag);
  }
  speed = clampf(speed, -maxReverse, maxSpeed);

  const float sp = std::fabs(speed);
  float turnRate = 2.45f * clampf(sp / 3.5f, 0.0f, 1.0f) / (1.0f + sp * 0.032f);
  if (in.handbrake && sp > 6.0f) turnRate *= 1.38f;
  if (speed < 0.0f) turnRate = -turnRate;
  heading -= steerSmooth * turnRate * dt;

  const float fwdX = std::sin(heading), fwdZ = std::cos(heading);
  px += fwdX * speed * dt;
  pz += fwdZ * speed * dt;
  carX = px;
  carZ = pz;
  carHeading = heading;
  distanceDriven += sp * dt;

  timeOfDay += dt * (24.0f / 1440.0f);   // one game day per 24 real minutes
  if (timeOfDay >= 24.0f) timeOfDay -= 24.0f;
  collidePlayer();
  collideTraffic();
  if (map.inWater(px, pz)) {
    px = prevPx;
    pz = prevPz;
    speed *= -0.25f;
  }
  carX = px;
  carZ = pz;
  carHeading = heading;
  updateTraffic(dt);
  updatePeds(dt);
  for (Airplane& a : planes) {
    a.orbitAngle += a.omega * dt;
    a.x = a.centerX + std::cos(a.orbitAngle) * a.orbitR;
    a.z = a.centerZ + std::sin(a.orbitAngle) * a.orbitR;
    float dir = (a.omega >= 0.0f) ? 1.0f : -1.0f;
    a.heading = std::atan2(-std::sin(a.orbitAngle) * dir, std::cos(a.orbitAngle) * dir);
    a.bank = (a.omega >= 0.0f) ? -0.18f : 0.18f;
  }

  if (!std::isfinite(px) || !std::isfinite(pz) || !std::isfinite(heading) ||
      !std::isfinite(speed)) {
    px = prevPx;
    pz = prevPz;
    carX = prevPx;
    carZ = prevPz;
    heading = prevHeading;
    carHeading = prevHeading;
    speed = 0.0f;
  }

  // Close GTA V chase camera for cars & motorbikes.
  const float surfY = map.roadSurfaceY(px, pz);
  const bool twoWheel = (model == VEH_MOTO || model == VEH_TUKTUK);
  const float back = twoWheel ? (4.1f + sp * 0.04f) : (5.8f + sp * 0.05f);
  const float height = surfY + (twoWheel ? 2.15f : 2.55f) + sp * 0.018f;
  const float wantX = px - fwdX * back;
  const float wantZ = pz - fwdZ * back;
  const float k = clampf(dt * (5.0f + sp * 0.12f), 0.0f, 1.0f);
  camX = lerpf(camX, wantX, k);
  camZ = lerpf(camZ, wantZ, k);
  camY = lerpf(camY, height, clampf(dt * 3.5f, 0.0f, 1.0f));

  // Do not let the camera sit inside a wall: pull it towards the car and lift it.
  for (int i = 0; i < 12 && cameraBlocked(camX, camZ); i++) {
    camX = lerpf(camX, px, 0.34f);
    camZ = lerpf(camZ, pz, 0.34f);
    camY = lerpf(camY, height + 2.2f, 0.30f);
  }
  camYaw += angleDelta(camYaw, heading) * clampf(dt * 5.2f, 0.0f, 1.0f);
  camFov = lerpf(camFov, 0.86f + clampf(sp / maxSpeed, 0.0f, 1.0f) * 0.18f,
                 clampf(dt * 2.5f, 0.0f, 1.0f));

  if (!std::isfinite(camX) || !std::isfinite(camY) || !std::isfinite(camZ) ||
      !std::isfinite(camYaw) || !std::isfinite(camFov)) {
    camYaw = heading;
    camX = px - std::sin(heading) * 5.8f;
    camZ = pz - std::cos(heading) * 5.8f;
    camY = surfY + 2.55f;
    camFov = 0.86f;
  }
}

}  // namespace pp
