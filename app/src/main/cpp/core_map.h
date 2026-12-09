// Binary map (.ppmap) loader and collision queries.
// Platform independent: compiled for Android and for the host test harness.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pp {

// Road classes; must match tools/import_map.py.
enum RoadClass : uint8_t {
  ROAD_TRUNK = 0, ROAD_PRIMARY = 1, ROAD_SECONDARY = 2, ROAD_TERTIARY = 3,
  ROAD_RESIDENTIAL = 4, ROAD_SERVICE = 5, ROAD_FOOT = 6
};

enum BuildingKind : uint8_t {
  BLD_OTHER = 0, BLD_RESIDENTIAL = 1, BLD_SHOP = 2, BLD_APARTMENT = 3,
  BLD_HOTEL = 4, BLD_SCHOOL = 5, BLD_TEMPLE = 6, BLD_MARKET = 7,
  BLD_GOVERNMENT = 8, BLD_INDUSTRIAL = 9
};

struct RoadPt {
  float x = 0, z = 0;
};

struct Road {
  uint32_t nameOff = 0;
  uint8_t cls = 4;
  uint8_t lanes = 2;
  uint8_t flags = 0;   // bit0 bridge, bit1 oneway
  uint8_t pad = 0;
  uint32_t firstPt = 0;
  uint32_t ptCount = 0;
};

struct Building {
  uint32_t nameOff = 0;
  uint8_t kind = 0;
  uint8_t tile = 0;
  uint16_t levels = 3;
  float height = 10.0f;
  uint32_t firstPt = 0;
  uint32_t ptCount = 0;
};

struct WaterPoly {
  uint32_t firstPt = 0;
  uint32_t ptCount = 0;
};

struct BridgeSeg {
  float ax = 0, az = 0;
  float bx = 0, bz = 0;
  float halfW = 4.0f;
  float ya = 0.06f;
  float yb = 0.06f;
  bool elevated = false;
};

// Grid index used for both rendering chunks and collision broad phase.
class BuildingGrid {
 public:
  void build(const std::vector<Building>& buildings,
             const std::vector<RoadPt>& pts, float cellSize);
  void cellRange(float x, float z, float radius, int& x0, int& z0, int& x1, int& z1) const;
  // Calls fn(index) once for every building whose footprint overlaps the query box.
  template <typename Fn>
  void query(float x, float z, float radius, Fn fn) const {
    if (collItems_.empty() || nx_ <= 0 || nz_ <= 0) return;
    int x0, z0, x1, z1;
    cellRange(x, z, radius, x0, z0, x1, z1);
    curStamp_++;
    if (curStamp_ == 0) {
      std::fill(stamp_.begin(), stamp_.end(), 0u);
      curStamp_ = 1;
    }
    for (int cz = z0; cz <= z1; cz++) {
      for (int cx = x0; cx <= x1; cx++) {
        const int c = cz * nx_ + cx;
        for (uint32_t k = collStart_[c]; k < collStart_[c + 1]; k++) {
          const uint32_t idx = collItems_[k];
          if (stamp_[idx] != curStamp_) {
            stamp_[idx] = curStamp_;
            fn(idx);
          }
        }
      }
    }
  }
  template <typename Fn>
  void forEachInCell(int cx, int cz, Fn fn) const {
    if (cx < 0 || cz < 0 || cx >= nx_ || cz >= nz_) return;
    const int c = cz * nx_ + cx;
    for (uint32_t k = cellStart_[c]; k < cellStart_[c + 1]; k++) fn(items_[k]);
  }
  float cellSize() const { return cell_; }
  int cellsX() const { return nx_; }
  int cellsZ() const { return nz_; }
  float originX() const { return minX_; }
  float originZ() const { return minZ_; }
  bool empty() const { return items_.empty(); }

 private:
  float cell_ = 50.0f;
  float minX_ = 0, minZ_ = 0;
  int nx_ = 0, nz_ = 0;
  std::vector<uint32_t> cellStart_;
  std::vector<uint32_t> items_;
  std::vector<uint32_t> collStart_;
  std::vector<uint32_t> collItems_;
  mutable std::vector<uint32_t> stamp_;
  mutable uint32_t curStamp_ = 1;
};

class MapData {
 public:
  double lat0 = 0, lon0 = 0;
  float minX = 0, maxX = 0, minZ = 0, maxZ = 0;

  std::vector<char> names;
  std::vector<Road> roads;
  std::vector<RoadPt> roadPts;
  std::vector<Building> buildings;
  std::vector<RoadPt> buildPts;
  std::vector<WaterPoly> waters;
  std::vector<RoadPt> waterPts;
  std::vector<BridgeSeg> bridgeSegs;

  BuildingGrid grid;

  bool load(const uint8_t* data, size_t size);
  const char* name(uint32_t off) const;
  // Why the last load() failed; empty when it succeeded.
  const char* lastError() const { return lastError_; }

  // Nearest point on a drivable road to (x, z); returns false if none within
  // maxDist. `heading` receives the direction of travel along the segment.
  bool nearestRoadPoint(float x, float z, float maxDist,
                        float* outX, float* outZ, float* outHeading) const;

  bool drivable(uint8_t cls) const { return cls <= ROAD_RESIDENTIAL; }
  bool onBridge(float x, float z) const;
  float roadSurfaceY(float x, float z) const;
  bool inWater(float x, float z) const;
  bool isOnRoad(float x, float z, float pad = 0.0f) const;
  float roadWidth(uint8_t cls) const;

 private:
  struct RoadSegEntry { float ax, az, bx, bz, half; };
  void buildBridgeTable();
  void buildRoadGrid();
  std::vector<RoadSegEntry> roadSegs_;
  std::vector<std::vector<uint32_t>> roadGrid_;
  const char* lastError_ = "";
};

// Push a circle out of one building polygon. Returns true when it overlapped;
// outDx/outDz receive the smallest translation that resolves it.
bool pushCircleOutOfPolygon(const MapData& map, const Building& b, float x, float z,
                            float radius, float* outDx, float* outDz);

// Point-in-polygon (winding) test against a map polygon.
bool pointInPolygon(const std::vector<RoadPt>& pts, uint32_t first, uint32_t count,
                    float x, float z);

}  // namespace pp
