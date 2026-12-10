#include "core_game.h"

#include <algorithm>
#include <cmath>

#include "core_math.h"

namespace pp {

VehicleDims vehicleDims(int variant) {
  const VehicleSpec& s = vehicleSpec(variant);
  return {s.length, s.width, s.height};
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
  model = vehicleFirstOfKind(VK_SUV) + 2;   // start in a mid-size SUV
  resetPlayer(x, z, h);
  spawnTraffic(110);   // after the player, so traffic can keep clear of it
  spawnPeds(320);
  spawnPlanes();
  return true;
}

void Game::spawnPlanes() {
  planes.clear();
  // Circle over the area the player starts in, so the jets are easy to spot.
  for (int i = 0; i < 3; i++) {
    Plane p;
    p.cx = px + rndRange(-250.0f, 250.0f);
    p.cz = pz + rndRange(-250.0f, 250.0f);
    p.radius = rndRange(420.0f, 820.0f);
    p.height = rndRange(140.0f, 240.0f);
    p.angle = rndRange(0.0f, 6.2831f);
    p.speed = rndRange(0.045f, 0.085f);
    p.variant = i == 1 ? 1 : 0;
    p.x = p.cx + std::cos(p.angle) * p.radius;
    p.z = p.cz + std::sin(p.angle) * p.radius;
    p.heading = -p.angle;
    p.bank = 0.22f;
    planes.push_back(p);
  }
}

void Game::updatePlanes(float dt) {
  for (Plane& p : planes) {
    p.angle += p.speed * dt;
    if (p.angle > 6.2831853f) p.angle -= 6.2831853f;
    p.x = p.cx + std::cos(p.angle) * p.radius;
    p.z = p.cz + std::sin(p.angle) * p.radius;
    p.heading = -p.angle;
    p.bank = 0.22f;
  }
}

void Game::worldFromLatLon(double lat, double lon, float* x, float* z) const {
  const double mPerDegLat = 110574.0;
  const double mPerDegLon = 111320.0 * std::cos(map.lat0 * 3.14159265358979323846 / 180.0);
  *x = static_cast<float>((lon - map.lon0) * mPerDegLon);
  *z = static_cast<float>((map.lat0 - lat) * mPerDegLat);
}

void Game::resetPlayer(float x, float z, float newHeading) {
  px = x;
  pz = z;
  heading = newHeading;
  speed = 0.0f;
  steerSmooth = 0.0f;
  camYaw = newHeading;
  const float back = 13.0f;
  camX = x - std::sin(newHeading) * back;
  camZ = z - std::cos(newHeading) * back;
  camY = 7.2f;
}

void Game::respawnActors() {
  traffic.clear();
  peds.clear();
  spawnTraffic(110);
  spawnPeds(320);
  spawnPlanes();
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

  // Grid index of drivable roads (250 m cells) for local spawning.
  roadCells_.clear();
  const float cell = 250.0f;
  for (uint32_t ri : drivableRoads_) {
    const Road& rd = map.roads[ri];
    for (uint32_t k = 0; k < rd.ptCount; k += 2) {
      const RoadPt& p = map.roadPts[rd.firstPt + k];
      const int64_t cx = static_cast<int64_t>(std::floor(p.x / cell));
      const int64_t cz = static_cast<int64_t>(std::floor(p.z / cell));
      const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
                           static_cast<uint32_t>(cz);
      std::vector<uint32_t>& v = roadCells_[key];
      if (v.empty() || v.back() != ri) v.push_back(ri);
    }
  }
}

bool Game::localRoadSpot(float minD, float maxD, uint32_t* road, float* s, float* x,
                         float* z, float* heading) {
  if (roadCells_.empty()) return false;
  const float cell = 250.0f;
  const int64_t cx = static_cast<int64_t>(std::floor(px / cell));
  const int64_t cz = static_cast<int64_t>(std::floor(pz / cell));
  const int reach = static_cast<int>(std::ceil(maxD / cell)) + 1;
  for (int t = 0; t < 48; t++) {
    const int64_t ccx = cx + static_cast<int64_t>(rnd01() * (2 * reach + 1)) - reach;
    const int64_t ccz = cz + static_cast<int64_t>(rnd01() * (2 * reach + 1)) - reach;
    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(ccx)) << 32) |
                         static_cast<uint32_t>(ccz);
    auto it = roadCells_.find(key);
    if (it == roadCells_.end() || it->second.empty()) continue;
    const size_t pickIdx = static_cast<size_t>(rnd01() * it->second.size()) % it->second.size();
    const uint32_t ri = it->second[pickIdx];
    const float len = roads_.total[ri];
    if (len < 20.0f) continue;
    const float ss = rnd01() * len;
    float sx = 0, sz = 0, sh = 0;
    if (!sampleRoad(ri, ss, &sx, &sz, &sh)) continue;
    const float d = std::hypot(sx - px, sz - pz);
    if (d < minD || d > maxD) continue;
    *road = ri;
    *s = ss;
    *x = sx;
    *z = sz;
    *heading = sh;
    return true;
  }
  return false;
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
    float sx = 0, sz = 0, sh = 0;
    if (!localRoadSpot(25.0f, 300.0f, &c.road, &c.s, &sx, &sz, &sh)) {
      c.road = drivableRoads_[static_cast<size_t>(rnd01() * drivableRoads_.size()) % drivableRoads_.size()];
      c.s = rndRange(0.0f, roads_.total[c.road]);
      if (!sampleRoad(c.road, c.s, &sx, &sz, &sh)) continue;
    }
    c.dir = rnd01() < 0.5f ? -1.0f : 1.0f;
    c.speed = rndRange(6.0f, 14.0f);
    // Weighted mix of the 100 variants: Phnom Penh traffic is motorcycle heavy.
    const float pick = rnd01();
    int lo = 0, hi = 0;
    if (pick < 0.42f) {
      lo = vehicleFirstOfKind(VK_SCOOTER);
      hi = vehicleFirstOfKind(VK_TOURING) + vehicleKindCount(VK_TOURING) - 1;
    } else if (pick < 0.56f) {
      lo = vehicleFirstOfKind(VK_TUKTUK);
      hi = lo + vehicleKindCount(VK_TUKTUK) - 1;
    } else if (pick < 0.82f) {
      lo = vehicleFirstOfKind(VK_SEDAN);
      hi = vehicleFirstOfKind(VK_PICKUP) - 1;
    } else if (pick < 0.93f) {
      lo = vehicleFirstOfKind(VK_PICKUP);
      hi = vehicleFirstOfKind(VK_TRUCK) - 1;
    } else {
      lo = vehicleFirstOfKind(VK_TRUCK);
      hi = vehicleFirstOfKind(VK_TUKTUK) - 1;
    }
    c.model = lo + static_cast<int>(rnd01() * (hi - lo + 1));
    if (c.model > hi) c.model = hi;
    c.wobble = rndRange(0.0f, 6.2831f);
    c.x = sx;
    c.z = sz;
    c.heading = sh;
    traffic.push_back(c);
  }
}

void Game::updateTraffic(float dt) {
  for (TrafficCar& c : traffic) {
    const float len = roads_.total[c.road];
    if (len < 1.0f) continue;
    c.s += c.speed * dt * c.dir;
    if (c.s > len) { c.s = len; c.dir = -1.0f; }
    if (c.s < 0.0f) { c.s = 0.0f; c.dir = 1.0f; }
    float hx = 0;
    if (!sampleRoad(c.road, c.s, &c.x, &c.z, &hx)) continue;
    const float wanted = c.dir > 0 ? hx : hx + 3.14159265f;
    c.heading += angleDelta(c.heading, wanted) * clampf(dt * 6.0f, 0.0f, 1.0f);
    c.wobble += dt;

    // Traffic that ends up on top of the player, or drifts far away, is moved
    // to another street so the road always feels busy.
    {
      const float rx = c.x - px, rz = c.z - pz;
      const float d2c = rx * rx + rz * rz;
      if (d2c < 7.0f * 7.0f) {
        if (relocateTraffic(c, 45.0f, 200.0f)) continue;
      } else if (d2c > 380.0f * 380.0f) {
        if (relocateTraffic(c, 40.0f, 230.0f)) continue;
      }
    }

    // Keep traffic out of the player.
    const VehicleDims pd = vehicleDims(model);
    const float dx = c.x - px, dz = c.z - pz;
    const float minDist = 2.4f + pd.width * 0.5f;
    const float d2 = dx * dx + dz * dz;
    if (d2 < minDist * minDist && d2 > 1e-4f) {
      const float d = std::sqrt(d2);
      const float push = (minDist - d) * 0.5f;
      c.x += dx / d * push;
      c.z += dz / d * push;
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
    Pedestrian p;
    float rx = 0, rz = 0, rh = 0;
    if (!localRoadSpot(12.0f, 280.0f, &p.road, &p.s, &rx, &rz, &rh)) {
      p.road = drivableRoads_[static_cast<size_t>(rnd01() * (drivableRoads_.size() - 1))];
      if (roads_.total[p.road] < 12.0f) continue;
      p.s = rnd01() * roads_.total[p.road];
    }
    p.dir = rnd01() < 0.5f ? 1.0f : -1.0f;
    p.speed = 0.9f + rnd01() * 0.8f;
    p.phase = rnd01() * 6.2831f;
    p.variant = static_cast<int>(rnd01() * kPedVariants);
    if (p.variant >= kPedVariants) p.variant = kPedVariants - 1;
    float x = rx, z = rz, h = rh;
    if (!sampleRoad(p.road, p.s, &x, &z, &h)) continue;
    const Road& rd = map.roads[p.road];
    const float side = (p.dir > 0 ? 1.0f : -1.0f) * (map.roadWidth(rd.cls) * 0.5f + 1.4f);
    p.x = x + std::cos(h) * side;
    p.z = z - std::sin(h) * side;
    p.heading = h;
    peds.push_back(p);
  }
}

bool Game::relocateTraffic(TrafficCar& c, float minD, float maxD) {
  uint32_t ri = 0;
  float s = 0, x = 0, z = 0, h = 0;
  if (!localRoadSpot(minD, maxD, &ri, &s, &x, &z, &h)) return false;
  c.road = ri;
  c.s = s;
  c.x = x;
  c.z = z;
  c.heading = h;
  c.dir = 1.0f;
  return true;
}

bool Game::relocatePed(Pedestrian& p, float minD, float maxD) {
  uint32_t ri = 0;
  float s = 0, x = 0, z = 0, h = 0;
  if (!localRoadSpot(minD, maxD, &ri, &s, &x, &z, &h)) return false;
  const Road& rd = map.roads[ri];
  const float dir = rnd01() < 0.5f ? 1.0f : -1.0f;
  const float side = dir * (map.roadWidth(rd.cls) * 0.5f + 1.4f);
  p.road = ri;
  p.s = s;
  p.dir = dir;
  p.x = x + std::cos(h) * side;
  p.z = z - std::sin(h) * side;
  p.heading = h + (dir > 0 ? 0.0f : 3.14159265f);
  return true;
}

void Game::updatePeds(float dt) {
  for (Pedestrian& p : peds) {
    const float len = roads_.total[p.road];
    if (len < 1.0f) continue;
    const float far2 = (p.x - px) * (p.x - px) + (p.z - pz) * (p.z - pz);
    if (far2 > 300.0f * 300.0f) {
      relocatePed(p, 30.0f, 260.0f);
      continue;
    }
    p.s += p.speed * dt * p.dir;
    if (p.s > len) { p.s = len; p.dir = -1.0f; }
    if (p.s < 0.0f) { p.s = 0.0f; p.dir = 1.0f; }
    float h = 0;
    if (!sampleRoad(p.road, p.s, &p.x, &p.z, &h)) continue;
    const Road& rd = map.roads[p.road];
    const float side = (p.dir > 0 ? 1.0f : -1.0f) * (map.roadWidth(rd.cls) * 0.5f + 1.4f);
    p.x += std::cos(h) * side;
    p.z -= std::sin(h) * side;
    p.heading = h + (p.dir > 0 ? 0.0f : 3.14159265f);
    p.phase += dt * (2.0f + p.speed * 2.5f);
  }
}

// Simple car-to-car bumping: the player is pushed out and loses speed.
void Game::collideTraffic() {
  const VehicleDims pd = vehicleDims(model);
  for (TrafficCar& c : traffic) {
    const VehicleDims d = vehicleDims(c.model);
    const float dx = px - c.x, dz = pz - c.z;
    const float minD = (pd.length + d.length) * 0.30f + 0.35f;
    const float d2 = dx * dx + dz * dz;
    if (d2 > minD * minD || d2 < 1e-4f) continue;
    const float dd = std::sqrt(d2);
    const float push = minD - dd;
    px += dx / dd * push * 0.55f;
    pz += dz / dd * push * 0.55f;
    c.x -= dx / dd * push * 0.35f;
    c.z -= dz / dd * push * 0.35f;
    speed *= 0.55f;
    c.speed *= 0.6f;
  }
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
  px = clampf(px, map.minX + 4.0f, map.maxX - 4.0f);
  pz = clampf(pz, map.minZ + 4.0f, map.maxZ - 4.0f);
}

void Game::update(float dt, const InputState& in) {
  if (dt <= 0.0f) return;
  if (dt > 0.05f) dt = 0.05f;
  elapsed += dt;

  steerSmooth = approach(steerSmooth, clampf(in.steer, -1.0f, 1.0f), dt * 7.0f);

  const float maxSpeed = 42.0f;      // ~150 km/h
  const float maxReverse = 9.0f;
  const float accel = 10.5f;

  if (in.throttle > 0.0f) {
    speed += accel * in.throttle * (1.0f - clampf(speed / maxSpeed, 0.0f, 1.0f)) * dt;
  }
  if (in.brake > 0.0f) {
    if (speed > 0.4f) {
      speed -= 16.0f * in.brake * dt;
    } else {
      speed -= 5.0f * in.brake * dt;   // roll backwards
      if (speed < -maxReverse) speed = -maxReverse;
    }
  }
  if (in.throttle <= 0.0f && in.brake <= 0.0f) {
    const float drag = 3.2f * dt + 0.012f * std::fabs(speed) * dt;
    if (speed > 0.0f) speed = std::max(0.0f, speed - drag);
    else if (speed < 0.0f) speed = std::min(0.0f, speed + drag);
  }
  speed = clampf(speed, -maxReverse, maxSpeed);

  const float sp = std::fabs(speed);
  float turnRate = 1.75f * clampf(sp / 7.0f, 0.0f, 1.0f) / (1.0f + sp * 0.05f);
  if (speed < 0.0f) turnRate = -turnRate;
  heading += steerSmooth * turnRate * dt;

  const float fwdX = std::sin(heading), fwdZ = std::cos(heading);
  px += fwdX * speed * dt;
  pz += fwdZ * speed * dt;
  distanceDriven += sp * dt;

  timeOfDay += dt * (24.0f / 1440.0f);   // one game day per 24 real minutes
  if (timeOfDay >= 24.0f) timeOfDay -= 24.0f;
  collidePlayer();
  collideTraffic();
  updateTraffic(dt);
  updatePeds(dt);
  updatePlanes(dt);

  // Chase camera: close and low, like a third-person driving game.
  const float back = 8.2f + sp * 0.07f;
  const float height = 3.55f + sp * 0.022f;
  const float wantX = px - fwdX * back;
  const float wantZ = pz - fwdZ * back;
  const float k = clampf(dt * (4.0f + sp * 0.12f), 0.0f, 1.0f);
  camX = lerpf(camX, wantX, k);
  camZ = lerpf(camZ, wantZ, k);
  camY = lerpf(camY, height, clampf(dt * 3.0f, 0.0f, 1.0f));

  // Do not let the camera sit inside a wall: pull it towards the car and lift it.
  for (int i = 0; i < 12 && cameraBlocked(camX, camZ); i++) {
    camX = lerpf(camX, px, 0.34f);
    camZ = lerpf(camZ, pz, 0.34f);
    camY = lerpf(camY, height + 2.6f, 0.30f);
  }
  camYaw += angleDelta(camYaw, heading) * clampf(dt * 4.5f, 0.0f, 1.0f);
  camFov = lerpf(camFov, 0.95f + clampf(sp / maxSpeed, 0.0f, 1.0f) * 0.20f,
                 clampf(dt * 2.0f, 0.0f, 1.0f));
}

}  // namespace pp
