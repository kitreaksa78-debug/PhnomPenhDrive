#include "core_map.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core_math.h"

namespace pp {
namespace {

// Bounds-checked little-endian reader.
class Reader {
 public:
  Reader(const uint8_t* data, size_t size) : p_(data), end_(data + size) {}
  bool ok() const { return !failed_; }
  size_t left() const { return static_cast<size_t>(end_ - p_); }

  template <typename T>
  bool get(T* out) {
    if (failed_ || left() < sizeof(T)) { failed_ = true; return false; }
    std::memcpy(out, p_, sizeof(T));
    p_ += sizeof(T);
    return true;
  }
  bool bytes(void* dst, size_t n) {
    if (failed_ || left() < n) { failed_ = true; return false; }
    std::memcpy(dst, p_, n);
    p_ += n;
    return true;
  }
  const uint8_t* cursor() const { return p_; }
  bool skip(size_t n) {
    if (failed_ || left() < n) { failed_ = true; return false; }
    p_ += n;
    return true;
  }

 private:
  const uint8_t* p_;
  const uint8_t* end_;
  bool failed_ = false;
};

bool saneShape(uint32_t first, uint32_t count, size_t total, uint32_t minCount = 3) {
  if (count < minCount) return false;
  if (first > total) return false;
  return static_cast<size_t>(first) + count <= total;
}

}  // namespace

float MapData::roadWidth(uint8_t cls) const {
  switch (cls) {
    case ROAD_TRUNK: return 18.0f;
    case ROAD_PRIMARY: return 15.0f;
    case ROAD_SECONDARY: return 12.0f;
    case ROAD_TERTIARY: return 10.0f;
    case ROAD_RESIDENTIAL: return 7.5f;
    case ROAD_SERVICE: return 5.0f;
    default: return 2.2f;
  }
}

const char* MapData::name(uint32_t off) const {
  if (off == 0xFFFFFFFFu || off >= names.size()) return "";
  return names.data() + off;
}

bool MapData::load(const uint8_t* data, size_t size) {
  *this = MapData{};
  auto fail = [this](const char* why) {
    lastError_ = why;
    return false;
  };
  if (!data || size < 64) return fail("buffer too small");
  Reader r(data, size);

  char magic[8];
  if (!r.bytes(magic, 8) || std::memcmp(magic, "PPMAP001", 8) != 0) return fail("bad magic");
  uint32_t version = 0, flags = 0, namesBytes = 0;
  if (!r.get(&version) || version != 1) return fail("bad version");
  if (!r.get(&flags) || !r.get(&namesBytes)) return fail("header truncated at names size");
  if (!r.get(&lat0) || !r.get(&lon0)) return fail("header truncated at origin");
  if (!r.get(&minX) || !r.get(&maxX) || !r.get(&minZ) || !r.get(&maxZ)) return fail("header truncated at bounds");
  if (!(maxX > minX) || !(maxZ > minZ)) return fail("degenerate bounds");
  if (namesBytes > r.left()) return fail("name blob larger than file");

  uint32_t nRoads = 0, nRoadPts = 0, nBuildings = 0, nBuildPts = 0, nWaters = 0, nWaterPts = 0;
  if (!r.get(&nRoads) || !r.get(&nRoadPts) || !r.get(&nBuildings) ||
      !r.get(&nBuildPts) || !r.get(&nWaters) || !r.get(&nWaterPts)) return fail("counts truncated");
  if (nRoads > 400000u || nBuildings > 600000u || nRoadPts > 8000000u || nBuildPts > 8000000u)
    return fail("implausible counts");

  names.assign(namesBytes, '\0');
  if (namesBytes && !r.bytes(names.data(), namesBytes)) return fail("name blob truncated");
  // Guarantee a terminator for the last name without trusting the exporter.
  if (!names.empty()) names.back() = '\0';

  roads.resize(nRoads);
  for (uint32_t i = 0; i < nRoads; i++) {
    Road& rd = roads[i];
    if (!r.get(&rd.nameOff) || !r.get(&rd.cls) || !r.get(&rd.lanes) ||
        !r.get(&rd.flags) || !r.get(&rd.pad) || !r.get(&rd.firstPt) ||
        !r.get(&rd.ptCount)) return fail("road table truncated");
    if (!saneShape(rd.firstPt, rd.ptCount, nRoadPts, 2)) return fail("road shape out of range");
    if (rd.cls > ROAD_FOOT) rd.cls = ROAD_SERVICE;
  }

  roadPts.resize(nRoadPts);
  for (uint32_t i = 0; i < nRoadPts; i++)
    if (!r.get(&roadPts[i].x) || !r.get(&roadPts[i].z)) return fail("road points truncated");

  buildings.resize(nBuildings);
  for (uint32_t i = 0; i < nBuildings; i++) {
    Building& b = buildings[i];
    if (!r.get(&b.nameOff) || !r.get(&b.kind) || !r.get(&b.tile) ||
        !r.get(&b.levels) || !r.get(&b.height) || !r.get(&b.firstPt) ||
        !r.get(&b.ptCount)) return fail("building table truncated");
    if (!saneShape(b.firstPt, b.ptCount, nBuildPts)) return fail("building shape out of range");
    if (b.tile > 7) b.tile = 0;
    if (!(b.height >= 2.0f && b.height <= 400.0f)) b.height = 10.0f;
  }

  buildPts.resize(nBuildPts);
  for (uint32_t i = 0; i < nBuildPts; i++)
    if (!r.get(&buildPts[i].x) || !r.get(&buildPts[i].z)) return fail("building points truncated");

  waters.resize(nWaters);
  for (uint32_t i = 0; i < nWaters; i++) {
    if (!r.get(&waters[i].firstPt) || !r.get(&waters[i].ptCount)) return fail("water table truncated");
    if (!saneShape(waters[i].firstPt, waters[i].ptCount, nWaterPts)) return fail("water shape out of range");
  }

  waterPts.resize(nWaterPts);
  for (uint32_t i = 0; i < nWaterPts; i++)
    if (!r.get(&waterPts[i].x) || !r.get(&waterPts[i].z)) return fail("water points truncated");

  if (!r.ok()) return fail("trailing data truncated");

  // Reject coordinates so far away that they can only be projection mistakes.
  const float limit = 60000.0f;
  for (const RoadPt& p : buildPts)
    if (!(p.x > -limit && p.x < limit && p.z > -limit && p.z < limit))
      return fail("building coordinate out of range");

  grid.build(buildings, buildPts, 50.0f);
  buildBridgeTable();
  buildRoadGrid();
  return true;
}

void MapData::buildBridgeTable() {
  bridgeSegs.clear();
  for (const Road& rd : roads) {
    if ((rd.flags & 1) == 0 || rd.ptCount < 2) continue;
    float totalLen = 0.0f;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = roadPts[rd.firstPt + k];
      const RoadPt& b = roadPts[rd.firstPt + k + 1];
      totalLen += std::hypot(b.x - a.x, b.z - a.z);
    }
    if (totalLen < 0.5f) continue;

    const bool elevated = (totalLen >= 20.0f);
    const float ramp = elevated ? std::min(totalLen * 0.30f, 18.0f) : 1.0f;
    const float halfW = std::max(2.2f, rd.lanes * 1.85f);

    auto heightAtS = [&](float s) -> float {
      if (!elevated) return 0.06f;
      float t = 1.0f;
      if (s < ramp) t = s / ramp;
      else if (totalLen - s < ramp) t = (totalLen - s) / ramp;
      t = clampf(t, 0.0f, 1.0f);
      // Smoothstep ramp so cars enter/exit bridges smoothly.
      t = t * t * (3.0f - 2.0f * t);
      return lerpf(0.06f, 3.20f, t);
    };

    float acc = 0.0f;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = roadPts[rd.firstPt + k];
      const RoadPt& b = roadPts[rd.firstPt + k + 1];
      const float segLen = std::hypot(b.x - a.x, b.z - a.z);
      if (segLen < 0.3f) {
        acc += segLen;
        continue;
      }
      const int steps = elevated ? std::max(1, static_cast<int>(std::ceil(segLen / 12.0f))) : 1;
      for (int st = 0; st < steps; st++) {
        const float u0 = static_cast<float>(st) / steps;
        const float u1 = static_cast<float>(st + 1) / steps;
        BridgeSeg seg;
        seg.ax = lerpf(a.x, b.x, u0);
        seg.az = lerpf(a.z, b.z, u0);
        seg.bx = lerpf(a.x, b.x, u1);
        seg.bz = lerpf(a.z, b.z, u1);
        seg.halfW = halfW;
        seg.ya = heightAtS(acc + segLen * u0);
        seg.yb = heightAtS(acc + segLen * u1);
        seg.elevated = elevated;
        bridgeSegs.push_back(seg);
      }
      acc += segLen;
    }
  }
}

void BuildingGrid::build(const std::vector<Building>& buildings,
                         const std::vector<RoadPt>& pts, float cellSize) {
  cell_ = cellSize > 1.0f ? cellSize : 50.0f;
  cellStart_.clear();
  items_.clear();
  collStart_.clear();
  collItems_.clear();
  stamp_.clear();
  curStamp_ = 1;
  if (buildings.empty() || pts.empty()) { nx_ = nz_ = 0; return; }

  float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f;
  for (const RoadPt& p : pts) {
    if (p.x < minX) minX = p.x;
    if (p.x > maxX) maxX = p.x;
    if (p.z < minZ) minZ = p.z;
    if (p.z > maxZ) maxZ = p.z;
  }
  minX_ = minX;
  minZ_ = minZ;
  nx_ = static_cast<int>((maxX - minX) / cell_) + 1;
  nz_ = static_cast<int>((maxZ - minZ) / cell_) + 1;
  if (nx_ < 1) nx_ = 1;
  if (nz_ < 1) nz_ = 1;
  if (static_cast<long long>(nx_) * nz_ > 4000000) { nx_ = nz_ = 0; return; }

  const size_t cells = static_cast<size_t>(nx_) * static_cast<size_t>(nz_);
  std::vector<uint32_t> counts(cells + 1, 0);
  std::vector<uint32_t> collCounts(cells + 1, 0);

  auto cellOf = [&](float x, float z, int& cx, int& cz) {
    cx = static_cast<int>((x - minX_) / cell_);
    cz = static_cast<int>((z - minZ_) / cell_);
    if (cx < 0) cx = 0;
    if (cz < 0) cz = 0;
    if (cx >= nx_) cx = nx_ - 1;
    if (cz >= nz_) cz = nz_ - 1;
  };

  // Centroid cell for rendering chunks (each building rendered once), plus
  // full AABB cell span for collision broad phase (large buildings never missed).
  std::vector<int> bcell(buildings.size(), 0);
  struct Span { int x0, z0, x1, z1; };
  std::vector<Span> bspan(buildings.size());
  size_t totalCollRefs = 0;
  for (size_t i = 0; i < buildings.size(); i++) {
    const Building& b = buildings[i];
    float sx = 0, sz = 0;
    float bMinX = 1e30f, bMaxX = -1e30f, bMinZ = 1e30f, bMaxZ = -1e30f;
    const uint32_t n = b.ptCount;
    for (uint32_t k = 0; k < n; k++) {
      const float vx = pts[b.firstPt + k].x;
      const float vz = pts[b.firstPt + k].z;
      sx += vx;
      sz += vz;
      if (vx < bMinX) bMinX = vx;
      if (vx > bMaxX) bMaxX = vx;
      if (vz < bMinZ) bMinZ = vz;
      if (vz > bMaxZ) bMaxZ = vz;
    }
    int cx, cz;
    cellOf(sx / n, sz / n, cx, cz);
    const int c = cz * nx_ + cx;
    bcell[i] = c;
    counts[c + 1]++;

    Span sp;
    cellOf(bMinX, bMinZ, sp.x0, sp.z0);
    cellOf(bMaxX, bMaxZ, sp.x1, sp.z1);
    bspan[i] = sp;
    for (int gz = sp.z0; gz <= sp.z1; gz++) {
      for (int gx = sp.x0; gx <= sp.x1; gx++) {
        collCounts[gz * nx_ + gx + 1]++;
        totalCollRefs++;
      }
    }
  }
  for (size_t c = 0; c < cells; c++) {
    counts[c + 1] += counts[c];
    collCounts[c + 1] += collCounts[c];
  }
  cellStart_ = counts;
  items_.resize(buildings.size());
  std::vector<uint32_t> cursor(cellStart_.begin(), cellStart_.end() - 1);
  for (size_t i = 0; i < buildings.size(); i++) items_[cursor[bcell[i]]++] = static_cast<uint32_t>(i);

  collStart_ = collCounts;
  collItems_.resize(totalCollRefs);
  std::vector<uint32_t> collCursor(collStart_.begin(), collStart_.end() - 1);
  for (size_t i = 0; i < buildings.size(); i++) {
    const Span& sp = bspan[i];
    for (int gz = sp.z0; gz <= sp.z1; gz++) {
      for (int gx = sp.x0; gx <= sp.x1; gx++) {
        collItems_[collCursor[gz * nx_ + gx]++] = static_cast<uint32_t>(i);
      }
    }
  }
  stamp_.assign(buildings.size(), 0u);
}

void BuildingGrid::cellRange(float x, float z, float radius, int& x0, int& z0,
                             int& x1, int& z1) const {
  if (nx_ <= 0 || nz_ <= 0) { x0 = z0 = 0; x1 = -1; z1 = -1; return; }
  x0 = static_cast<int>((x - radius - minX_) / cell_);
  x1 = static_cast<int>((x + radius - minX_) / cell_);
  z0 = static_cast<int>((z - radius - minZ_) / cell_);
  z1 = static_cast<int>((z + radius - minZ_) / cell_);
  if (x0 < 0) x0 = 0;
  if (z0 < 0) z0 = 0;
  if (x1 >= nx_) x1 = nx_ - 1;
  if (z1 >= nz_) z1 = nz_ - 1;
  if (x1 < x0) x1 = x0 - 1;
  if (z1 < z0) z1 = z0 - 1;
}

bool pointInPolygon(const std::vector<RoadPt>& pts, uint32_t first, uint32_t count,
                    float x, float z) {
  bool inside = false;
  for (uint32_t i = 0, j = count - 1; i < count; j = i++) {
    const float xi = pts[first + i].x, zi = pts[first + i].z;
    const float xj = pts[first + j].x, zj = pts[first + j].z;
    if (((zi > z) != (zj > z)) && (x < (xj - xi) * (z - zi) / (zj - zi) + xi))
      inside = !inside;
  }
  return inside;
}

bool pushCircleOutOfPolygon(const MapData& map, const Building& b, float x, float z,
                            float radius, float* outDx, float* outDz) {
  const uint32_t n = b.ptCount;
  if (n < 3) return false;
  const std::vector<RoadPt>& p = map.buildPts;

  // Cheap reject with the polygon bounding box.
  float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f;
  for (uint32_t i = 0; i < n; i++) {
    const RoadPt& q = p[b.firstPt + i];
    if (q.x < minX) minX = q.x;
    if (q.x > maxX) maxX = q.x;
    if (q.z < minZ) minZ = q.z;
    if (q.z > maxZ) maxZ = q.z;
  }
  if (x < minX - radius || x > maxX + radius || z < minZ - radius || z > maxZ + radius)
    return false;

  const bool inside = pointInPolygon(p, b.firstPt, n, x, z);

  // Nearest point on the outline.
  float bestD2 = 1e30f, bestX = x, bestZ = z;
  float bestNx = 0, bestNz = 0;
  for (uint32_t i = 0; i < n; i++) {
    const RoadPt& a = p[b.firstPt + i];
    const RoadPt& c = p[b.firstPt + (i + 1) % n];
    const float ex = c.x - a.x, ez = c.z - a.z;
    const float len2 = ex * ex + ez * ez;
    float t = 0.0f;
    if (len2 > 1e-6f) t = clampf(((x - a.x) * ex + (z - a.z) * ez) / len2, 0.0f, 1.0f);
    const float px = a.x + ex * t, pz = a.z + ez * t;
    const float d2 = (px - x) * (px - x) + (pz - z) * (pz - z);
    if (d2 < bestD2) {
      bestD2 = d2;
      bestX = px; bestZ = pz;
      const float l = std::sqrt(len2);
      bestNx = l > 1e-6f ? -ez / l : 0.0f;  // outward for a CCW ring in XZ
      bestNz = l > 1e-6f ? ex / l : 0.0f;
    }
  }
  if (bestD2 > radius * radius && !inside) return false;

  if (inside) {
    const float d = std::sqrt(bestD2);
    float ux, uz;
    if (d > 1e-3f) {
      ux = (bestX - x) / d;
      uz = (bestZ - z) / d;
    } else {
      ux = bestNx;
      uz = bestNz;
    }
    *outDx = ux * (d + radius + 0.02f);
    *outDz = uz * (d + radius + 0.02f);
  } else {
    const float d = std::sqrt(bestD2);
    const float need = radius - d;
    const float ux = (x - bestX) / (d > 1e-5f ? d : 1.0f);
    const float uz = (z - bestZ) / (d > 1e-5f ? d : 1.0f);
    *outDx = ux * need;
    *outDz = uz * need;
  }
  return true;
}

bool MapData::nearestRoadPoint(float x, float z, float maxDist, float* outX,
                              float* outZ, float* outHeading) const {
  float best = maxDist * maxDist;
  bool found = false;
  for (size_t ri = 0; ri < roads.size(); ri++) {
    const Road& rd = roads[ri];
    if (!drivable(rd.cls)) continue;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = roadPts[rd.firstPt + k];
      const RoadPt& b = roadPts[rd.firstPt + k + 1];
      const float ex = b.x - a.x, ez = b.z - a.z;
      const float len2 = ex * ex + ez * ez;
      float t = 0.0f;
      if (len2 > 1e-6f) t = clampf(((x - a.x) * ex + (z - a.z) * ez) / len2, 0.0f, 1.0f);
      const float px = a.x + ex * t, pz = a.z + ez * t;
      const float d2 = (px - x) * (px - x) + (pz - z) * (pz - z);
      if (d2 < best) {
        best = d2;
        found = true;
        *outX = px;
        *outZ = pz;
        *outHeading = std::atan2(ex, ez);
      }
    }
  }
  return found;
}

bool MapData::onBridge(float x, float z) const {
  for (const BridgeSeg& seg : bridgeSegs) {
    const float ex = seg.bx - seg.ax, ez = seg.bz - seg.az;
    const float len2 = ex * ex + ez * ez;
    if (len2 < 1e-4f) continue;
    const float t = clampf(((x - seg.ax) * ex + (z - seg.az) * ez) / len2, 0.0f, 1.0f);
    const float px = seg.ax + ex * t, pz = seg.az + ez * t;
    const float r = seg.halfW + 0.8f;
    if ((x - px) * (x - px) + (z - pz) * (z - pz) <= r * r) return true;
  }
  return false;
}

float MapData::roadSurfaceY(float x, float z) const {
  float bestY = 0.06f;
  float bestD2 = 1e30f;
  for (const BridgeSeg& seg : bridgeSegs) {
    if (!seg.elevated) continue;
    const float ex = seg.bx - seg.ax, ez = seg.bz - seg.az;
    const float len2 = ex * ex + ez * ez;
    if (len2 < 1e-4f) continue;
    const float t = clampf(((x - seg.ax) * ex + (z - seg.az) * ez) / len2, 0.0f, 1.0f);
    const float px = seg.ax + ex * t, pz = seg.az + ez * t;
    const float d2 = (x - px) * (x - px) + (z - pz) * (z - pz);
    const float r = seg.halfW + 0.8f;
    if (d2 <= r * r && d2 < bestD2) {
      bestD2 = d2;
      bestY = lerpf(seg.ya, seg.yb, t);
    }
  }
  return bestY;
}

bool MapData::inWater(float x, float z) const {
  if (onBridge(x, z)) return false;
  for (const WaterPoly& w : waters) {
    if (pointInPolygon(waterPts, w.firstPt, w.ptCount, x, z)) return true;
  }
  return false;
}


void MapData::buildRoadGrid() {
  roadSegs_.clear();
  constexpr float kCell = 40.0f;
  constexpr int kGridW = 220;
  constexpr int kHalf = kGridW / 2;
  roadGrid_.assign(kGridW * kGridW, {});
  for (const Road& rd : roads) {
    if (rd.ptCount < 2) continue;
    const float hw = roadWidth(rd.cls) * 0.5f;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = roadPts[rd.firstPt + k];
      const RoadPt& b = roadPts[rd.firstPt + k + 1];
      if (std::hypot(b.x - a.x, b.z - a.z) < 0.3f) continue;
      const uint32_t si = static_cast<uint32_t>(roadSegs_.size());
      roadSegs_.push_back({a.x, a.z, b.x, b.z, hw});
      int gx0 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor((std::min(a.x, b.x) - hw - 3.0f) / kCell)) + kHalf));
      int gx1 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor((std::max(a.x, b.x) + hw + 3.0f) / kCell)) + kHalf));
      int gz0 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor((std::min(a.z, b.z) - hw - 3.0f) / kCell)) + kHalf));
      int gz1 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor((std::max(a.z, b.z) + hw + 3.0f) / kCell)) + kHalf));
      for (int gz = gz0; gz <= gz1; gz++) {
        for (int gx = gx0; gx <= gx1; gx++) {
          roadGrid_[gz * kGridW + gx].push_back(si);
        }
      }
    }
  }
}

bool MapData::isOnRoad(float x, float z, float pad) const {
  if (roadGrid_.empty()) return false;
  constexpr float kCell = 40.0f;
  constexpr int kGridW = 220;
  constexpr int kHalf = kGridW / 2;
  int gx = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(x / kCell)) + kHalf));
  int gz = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(z / kCell)) + kHalf));
  for (uint32_t si : roadGrid_[gz * kGridW + gx]) {
    const RoadSegEntry& seg = roadSegs_[si];
    const float vx = seg.bx - seg.ax, vz = seg.bz - seg.az;
    const float l2 = vx * vx + vz * vz;
    if (l2 < 0.01f) continue;
    float t = ((x - seg.ax) * vx + (z - seg.az) * vz) / l2;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    const float dx = x - (seg.ax + vx * t);
    const float dz = z - (seg.az + vz * t);
    const float r = seg.half + pad;
    if (dx * dx + dz * dz < r * r) return true;
  }
  return false;
}

}  // namespace pp
