#include "mesh_environment.h"

#include <algorithm>
#include <cmath>

namespace pp {
namespace {

void buildTreeLODs(LODGroup& grp) {
  grp.name = "StreetTree3D";
  grp.lodDistances[0] = 40.0f;
  grp.lodDistances[1] = 100.0f;
  grp.lodDistances[2] = 220.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int tSeg = (l == LOD0) ? 8 : (l == LOD1 ? 6 : 4);
    int cSl = (l == LOD0) ? 10 : (l == LOD1 ? 7 : 5);
    int cSt = (l == LOD0) ? 7 : (l == LOD1 ? 5 : 4);

    // Tapered 3D trunk
    mb.setMaterial(mat::bark());
    mb.addCylinder(v3(0, 0, 0), 0.24f, 0.13f, 2.8f, tSeg);

    // 3D primary branches
    if (l <= LOD1) {
      for (int b = 0; b < 4; b++) {
        float a = b * 1.5707963f + 0.4f;
        M4 bRot = matMul(matTranslate(v3(0, 2.3f, 0)),
                         matMul(matRotY(a), matRotZ(0.62f)));
        mb.addCylinder(v3(0, 0, 0), 0.09f, 0.04f, 1.35f, 5, true, true, &bRot);
      }
    }

    // Multi-layered 3D foliage canopy clusters (no flat billboard sprites)
    mb.setMaterial(mat::foliage({0.16f, 0.42f, 0.14f}));
    mb.addEllipsoid(v3(0, 3.9f, 0), v3(1.65f, 1.25f, 1.65f), cSl, cSt);
    if (l <= LOD2) {
      mb.setMaterial(mat::foliage({0.20f, 0.48f, 0.16f}));
      mb.addEllipsoid(v3(-0.85f, 3.3f, 0.55f), v3(1.05f, 0.85f, 1.05f), cSl, cSt);
      mb.addEllipsoid(v3(0.85f, 3.4f, -0.50f), v3(1.10f, 0.88f, 1.10f), cSl, cSt);
    }
    if (l == LOD0) {
      mb.setMaterial(mat::foliage({0.24f, 0.52f, 0.18f}));
      mb.addEllipsoid(v3(0.15f, 4.7f, 0.20f), v3(1.00f, 0.78f, 1.00f), cSl, cSt);
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 2.2f, 0}, {0.35f, 2.2f, 0.35f}};
}

void buildStreetLampLODs(LODGroup& grp) {
  grp.name = "StreetLamp";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int seg = (l == LOD0) ? 8 : 5;
    mb.setMaterial(mat::steel());
    mb.addCylinder(v3(0, 0, 0), 0.14f, 0.08f, 6.2f, seg);
    if (l <= LOD2) {
      M4 arm = matMul(matTranslate(v3(0, 6.1f, 0)), matRotZ(-1.25f));
      mb.addCylinder(v3(0, 0, 0), 0.06f, 0.05f, 1.45f, seg, true, true, &arm);
    }
    mb.setMaterial(mat::headlight());
    mb.addBox(v3(1.35f, 6.45f, 0), v3(0.46f, 0.12f, 0.24f));
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 3.0f, 0}, {0.2f, 3.0f, 0.2f}};
}

void buildTrafficLightLODs(LODGroup& grp) {
  grp.name = "TrafficLight";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int seg = (l == LOD0) ? 8 : 5;
    mb.setMaterial(mat::darkTrim());
    mb.addCylinder(v3(0, 0, 0), 0.15f, 0.11f, 5.4f, seg);
    mb.addBox(v3(1.8f, 5.2f, 0), v3(3.6f, 0.16f, 0.16f));
    // Signal housing
    mb.addBox(v3(2.8f, 4.75f, 0), v3(0.32f, 0.92f, 0.28f));
    if (l <= LOD1) {
      mb.setMaterial(mat::brakeLight());
      mb.addBox(v3(2.8f, 5.02f, 0.15f), v3(0.18f, 0.18f, 0.03f));
      mb.setMaterial(mat::neonSign({1.0f, 0.72f, 0.10f}));
      mb.addBox(v3(2.8f, 4.75f, 0.15f), v3(0.18f, 0.18f, 0.03f));
      mb.setMaterial(mat::neonSign({0.14f, 0.92f, 0.32f}));
      mb.addBox(v3(2.8f, 4.48f, 0.15f), v3(0.18f, 0.18f, 0.03f));
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 2.7f, 0}, {0.2f, 2.7f, 0.2f}};
}

void buildRoadSignLODs(LODGroup& grp) {
  grp.name = "RoadSign";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::steel());
    mb.addCylinder(v3(0, 0, 0), 0.045f, 0.045f, 2.6f, 6);
    mb.setMaterial(mat::carPaint({0.86f, 0.14f, 0.12f}));
    mb.addBox(v3(0, 2.45f, 0.04f), v3(0.68f, 0.68f, 0.04f));
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 1.3f, 0}, {0.15f, 1.3f, 0.15f}};
}

void buildUtilityPoleLODs(LODGroup& grp) {
  grp.name = "UtilityPole";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::concrete({0.64f, 0.63f, 0.60f}));
    mb.addCylinder(v3(0, 0, 0), 0.18f, 0.12f, 8.2f, l <= LOD1 ? 8 : 5);
    mb.setMaterial(mat::steel());
    mb.addBox(v3(0, 7.6f, 0), v3(1.8f, 0.10f, 0.10f));
    mb.addBox(v3(0, 6.8f, 0), v3(1.4f, 0.09f, 0.09f));
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 4.0f, 0}, {0.22f, 4.0f, 0.22f}};
}

void buildBarrierLODs(LODGroup& grp) {
  grp.name = "RoadBarrier";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::concrete({0.78f, 0.76f, 0.72f}));
    mb.addBox(v3(0, 0.18f, 0), v3(0.56f, 0.36f, 2.4f));
    mb.addBox(v3(0, 0.56f, 0), v3(0.30f, 0.44f, 2.4f));
    if (l <= LOD1) {
      mb.setMaterial(mat::neonSign({0.95f, 0.68f, 0.10f}));
      mb.addBox(v3(0, 0.79f, 0), v3(0.32f, 0.08f, 0.80f));
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 0.45f, 0}, {0.30f, 0.45f, 1.2f}};
}

void buildDrainCoverLODs(LODGroup& grp) {
  grp.name = "DrainCover";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::darkTrim());
    mb.addBox(v3(0, 0.02f, 0), v3(0.65f, 0.04f, 0.85f));
    if (l == LOD0) {
      mb.setMaterial(mat::steel());
      for (int i = -2; i <= 2; i++) {
        mb.addBox(v3(0, 0.045f, i * 0.15f), v3(0.56f, 0.02f, 0.05f));
      }
    }
    grp.lods[l].computeBounds();
  }
}

void buildBenchLODs(LODGroup& grp) {
  grp.name = "StreetBench";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::steel());
    mb.addBox(v3(-0.75f, 0.22f, 0), v3(0.08f, 0.44f, 0.48f));
    mb.addBox(v3(0.75f, 0.22f, 0), v3(0.08f, 0.44f, 0.48f));
    mb.setMaterial(mat::wood({0.46f, 0.28f, 0.14f}));
    mb.addBox(v3(0, 0.46f, 0.04f), v3(1.70f, 0.06f, 0.46f));
    mb.addBox(v3(0, 0.78f, -0.18f), v3(1.70f, 0.40f, 0.06f));
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 0.45f, 0}, {0.85f, 0.45f, 0.30f}};
}

void buildShopSignLODs(LODGroup& grp) {
  grp.name = "ShopSign";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::steel());
    mb.addBox(v3(0, 3.2f, -0.35f), v3(0.08f, 0.08f, 0.70f));
    mb.setMaterial(mat::neonSign({0.98f, 0.36f, 0.18f}));
    mb.addBeveledBox(v3(0, 3.2f, 0.40f), v3(0.18f, 0.85f, 1.35f), 0.03f);
    grp.lods[l].computeBounds();
  }
}

}  // namespace


void buildAirplaneLODs(LODGroup& group) {
  group.name = "Airplane";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(group.lods[l]);
    int seg = (l == LOD0) ? 16 : (l == LOD1 ? 12 : 8);

    // Main fuselage (white airliner body along +Z forward)
    mb.setMaterial(mat::carPaint({0.94f, 0.95f, 0.97f}));
    M4 rotFus = matMul(matTranslate(v3(0, 0, -6.5f)), matRotX(1.5707963f));
    mb.addCylinder(v3(0, 0, 0), 1.45f, 1.45f, 13.5f, seg, true, true, &rotFus);
    // Tapered nose cone & tail cone
    M4 rotNose = matMul(matTranslate(v3(0, 0, 7.0f)), matRotX(1.5707963f));
    mb.addCylinder(v3(0, 0, 0), 1.45f, 0.28f, 3.6f, seg, true, true, &rotNose);
    M4 rotTail = matMul(matTranslate(v3(0, 0.20f, -10.8f)), matRotX(1.5707963f));
    mb.addCylinder(v3(0, 0, 0), 0.35f, 1.45f, 4.4f, seg, true, true, &rotTail);

    // Cambodian-inspired blue lower belly & red/gold cheatline
    if (l <= LOD1) {
      mb.setMaterial(mat::carPaint({0.08f, 0.24f, 0.56f}));
      mb.addBox(v3(0, -1.05f, 0.2f), v3(2.20f, 0.85f, 13.0f));
      mb.setMaterial(mat::carPaint({0.80f, 0.14f, 0.16f}));
      mb.addBox(v3(0, 0.05f, 0.2f), v3(2.94f, 0.22f, 13.2f));
    }

    // Cockpit windshield
    mb.setMaterial(mat::glass());
    mb.addBeveledBox(v3(0, 0.72f, 8.1f), v3(1.55f, 0.58f, 1.45f), 0.08f);

    // Swept main wings + upturned winglets
    mb.setMaterial(mat::carPaint({0.86f, 0.88f, 0.91f}));
    for (float sx : {-1.0f, 1.0f}) {
      M4 wingX = matMul(matTranslate(v3(sx * 7.2f, -0.35f, -0.6f)),
                        matMul(matRotY(sx * -0.34f), matRotZ(sx * 0.07f)));
      mb.addBeveledBox(v3(0, 0, 0), v3(13.8f, 0.28f, 3.2f), 0.04f, &wingX);
      if (l <= LOD1) {
        // Winglet
        M4 wletX = matMul(matTranslate(v3(sx * 13.8f, 0.65f, -2.9f)), matRotZ(sx * -0.25f));
        mb.setMaterial(mat::carPaint({0.08f, 0.24f, 0.56f}));
        mb.addBeveledBox(v3(0, 0, 0), v3(0.22f, 1.45f, 1.35f), 0.03f, &wletX);
        // Under-wing turbofan engine
        mb.setMaterial(mat::alloyRim());
        M4 engX = matMul(matTranslate(v3(sx * 4.6f, -1.25f, 0.45f)), matRotX(1.5707963f));
        mb.addCylinder(v3(0, 0, 0), 0.68f, 0.62f, 2.5f, seg, true, true, &engX);
        mb.setMaterial(mat::darkTrim());
        mb.addCylinder(v3(0, 0, 0.12f), 0.54f, 0.54f, 2.55f, seg, true, true, &engX);
        // Wingtip navigation lights (red port, green starboard)
        mb.setMaterial(sx < 0 ? mat::brakeLight() : mat::neonSign({0.14f, 0.96f, 0.28f}));
        mb.addBox(v3(sx * 13.7f, 0.15f, -2.8f), v3(0.35f, 0.28f, 0.35f));
        mb.setMaterial(mat::carPaint({0.86f, 0.88f, 0.91f}));
      }
    }

    // Horizontal & Vertical Tail Stabilizers
    for (float sx : {-1.0f, 1.0f}) {
      M4 htailX = matMul(matTranslate(v3(sx * 2.6f, 0.35f, -9.8f)), matRotY(sx * -0.35f));
      mb.addBeveledBox(v3(0, 0, 0), v3(4.6f, 0.20f, 1.75f), 0.03f, &htailX);
    }
    mb.setMaterial(mat::carPaint({0.08f, 0.24f, 0.56f}));
    M4 vtailX = matMul(matTranslate(v3(0, 2.65f, -9.5f)), matRotX(-0.32f));
    mb.addBeveledBox(v3(0, 0, 0), v3(0.28f, 3.9f, 2.5f), 0.04f, &vtailX);
    mb.setMaterial(mat::gold());
    mb.addBox(v3(0, 2.65f, -9.5f), v3(0.32f, 0.85f, 1.15f), &vtailX);

    group.lods[l].computeBounds();
  }
}

void EnvironmentMeshLibrary::buildAll() {
  buildTreeLODs(props_[PROP_TREE]);
  buildStreetLampLODs(props_[PROP_STREET_LAMP]);
  buildTrafficLightLODs(props_[PROP_TRAFFIC_LIGHT]);
  buildRoadSignLODs(props_[PROP_ROAD_SIGN]);
  buildUtilityPoleLODs(props_[PROP_UTILITY_POLE]);
  buildBarrierLODs(props_[PROP_BARRIER]);
  buildDrainCoverLODs(props_[PROP_DRAIN_COVER]);
  buildBenchLODs(props_[PROP_BENCH]);
  buildShopSignLODs(props_[PROP_SHOP_SIGN]);
  buildAirplaneLODs(airplane_);
}


static bool insideAnyBuilding(const MapData& map, float x, float z, float radius) {
  bool hit = false;
  map.grid.query(x, z, radius, [&](uint32_t bi) {
    if (hit) return;
    float dx = 0, dz = 0;
    if (pushCircleOutOfPolygon(map, map.buildings[bi], x, z, radius, &dx, &dz)) {
      hit = true;
    }
  });
  return hit;
}

void EnvironmentMeshLibrary::populateFromMap(const MapData& map,
                                             std::vector<PropInstance>& outProps,
                                             MeshData& outPowerLines,
                                             MeshData& outBridges) const {
  outProps.clear();
  outPowerLines.clear();
  outBridges.clear();
  MeshBuilder plBuilder(outPowerLines);
  MeshBuilder brBuilder(outBridges);

  uint32_t rng = 0x51A7F00Du;
  auto rnd = [&]() {
    rng = rng * 1664525u + 1013904223u;
    return static_cast<float>(rng & 0xFFFFu) / 65535.0f;
  };

  struct EnvRoadSeg { float ax, az, bx, bz, half; };
  std::vector<EnvRoadSeg> envSegs;
  envSegs.reserve(map.roadPts.size());
  constexpr float kEnvCell = 40.0f;
  constexpr int kEnvGridW = 220;
  constexpr int kEnvHalf = kEnvGridW / 2;
  std::vector<std::vector<uint32_t>> envGrid(kEnvGridW * kEnvGridW);
  for (size_t ri = 0; ri < map.roads.size(); ri++) {
    const Road& rd = map.roads[ri];
    float hw = map.roadWidth(rd.cls) * 0.5f;
    for (uint32_t pi = 0; pi + 1 < rd.ptCount; pi++) {
      RoadPt a = map.roadPts[rd.firstPt + pi];
      RoadPt b = map.roadPts[rd.firstPt + pi + 1];
      if (std::hypot(b.x - a.x, b.z - a.z) < 0.3f) continue;
      uint32_t si = static_cast<uint32_t>(envSegs.size());
      envSegs.push_back({a.x, a.z, b.x, b.z, hw});
      int gx0 = std::max(0, std::min(kEnvGridW - 1, static_cast<int>(std::floor((std::min(a.x, b.x) - hw - 3.0f) / kEnvCell)) + kEnvHalf));
      int gx1 = std::max(0, std::min(kEnvGridW - 1, static_cast<int>(std::floor((std::max(a.x, b.x) + hw + 3.0f) / kEnvCell)) + kEnvHalf));
      int gz0 = std::max(0, std::min(kEnvGridW - 1, static_cast<int>(std::floor((std::min(a.z, b.z) - hw - 3.0f) / kEnvCell)) + kEnvHalf));
      int gz1 = std::max(0, std::min(kEnvGridW - 1, static_cast<int>(std::floor((std::max(a.z, b.z) + hw + 3.0f) / kEnvCell)) + kEnvHalf));
      for (int gz = gz0; gz <= gz1; gz++)
        for (int gx = gx0; gx <= gx1; gx++)
          envGrid[gz * kEnvGridW + gx].push_back(si);
    }
  }
  auto isOnAnyRoad = [&](float x, float z, float margin) -> bool {
    int gx = std::max(0, std::min(kEnvGridW - 1, static_cast<int>(std::floor(x / kEnvCell)) + kEnvHalf));
    int gz = std::max(0, std::min(kEnvGridW - 1, static_cast<int>(std::floor(z / kEnvCell)) + kEnvHalf));
    for (uint32_t si : envGrid[gz * kEnvGridW + gx]) {
      const EnvRoadSeg& seg = envSegs[si];
      float vx = seg.bx - seg.ax, vz = seg.bz - seg.az;
      float l2 = vx * vx + vz * vz;
      if (l2 < 0.01f) continue;
      float t = std::max(0.0f, std::min(1.0f, ((x - seg.ax) * vx + (z - seg.az) * vz) / l2));
      float dx = x - (seg.ax + vx * t), dz = z - (seg.az + vz * t);
      float r = seg.half + margin;
      if (dx * dx + dz * dz < r * r) return true;
    }
    return false;
  };

  for (size_t ri = 0; ri < map.roads.size(); ri++) {
    const Road& r = map.roads[ri];
    if (r.ptCount < 2) continue;

    bool isMajor = (r.cls <= ROAD_SECONDARY);
    bool isBridge = (r.flags & 1) != 0;
    float roadHalfW = map.roadWidth(r.cls) * 0.5f;
    V3 prevPoleTop = {0, 0, 0};
    bool hasPrevPole = false;

    for (uint32_t pi = 0; pi + 1 < r.ptCount; pi++) {
      RoadPt a = map.roadPts[r.firstPt + pi];
      RoadPt b = map.roadPts[r.firstPt + pi + 1];
      float dx = b.x - a.x, dz = b.z - a.z;
      float segLen = std::sqrt(dx * dx + dz * dz);
      if (segLen < 4.0f) continue;

      float yaw = std::atan2(dx, dz);
      float nx = -dz / segLen, nz = dx / segLen;

      (void)isBridge;

      // Place street lamps, trees, utility poles, drainage covers, signs along major/medium roads
      if (r.cls <= ROAD_RESIDENTIAL) {
        float step = isMajor ? 28.0f : 42.0f;
        int n = static_cast<int>(segLen / step);
        for (int k = 0; k < n; k++) {
          float t = (k + 0.5f) / std::max(1, n);
          float px = lerpf(a.x, b.x, t);
          float pz = lerpf(a.z, b.z, t);
          float side = ((k + ri) & 1) ? 1.0f : -1.0f;
          float curbOff = roadHalfW + 0.85f;
          V3 curbPos = v3(px + nx * curbOff * side, 0.0f, pz + nz * curbOff * side);

          if (!insideAnyBuilding(map, curbPos.x, curbPos.z, 1.8f) && !isOnAnyRoad(curbPos.x, curbPos.z, 0.55f)) {
            if (isMajor && ((k + ri) % 2 == 0)) {
              outProps.push_back({PROP_STREET_LAMP, curbPos, yaw + (side > 0 ? 3.14159f : 0.0f), 1.0f});
            } else if (rnd() < 0.92f) {  // denser street trees, like tree-lined Phnom Penh boulevards
              outProps.push_back({PROP_TREE, curbPos, rnd() * 6.28f, 0.85f + rnd() * 0.45f});
            }
            if ((k + ri) % 4 == 0) {
              V3 drainPos = v3(px + nx * (roadHalfW - 0.45f) * side, 0.0f,
                               pz + nz * (roadHalfW - 0.45f) * side);
              outProps.push_back({PROP_DRAIN_COVER, drainPos, yaw, 1.0f});
            }
          }

          // Utility poles & power line cables on secondary/residential streets
          if (r.cls >= ROAD_SECONDARY && r.cls <= ROAD_RESIDENTIAL && (k % 2 == 0)) {
            V3 polePos = v3(px + nx * (roadHalfW + 1.2f), 0.0f, pz + nz * (roadHalfW + 1.2f));
            if (!insideAnyBuilding(map, polePos.x, polePos.z, 1.5f) && !isOnAnyRoad(polePos.x, polePos.z, 0.70f)) {
              outProps.push_back({PROP_UTILITY_POLE, polePos, yaw, 1.0f});
              V3 poleTop = polePos + v3(0, 7.6f, 0);
              if (hasPrevPole) {
                V3 d = poleTop - prevPoleTop;
                float dist = std::sqrt(dot(d, d));
                if (dist > 4.0f && dist < 65.0f) {
                  plBuilder.setMaterial(mat::darkTrim());
                  V3 mid = (prevPoleTop + poleTop) * 0.5f - v3(0, 0.45f, 0);
                  float cableYaw = std::atan2(d.x, d.z);
                  M4 cRot = matMul(matTranslate(mid), matRotY(cableYaw));
                  plBuilder.addBox(v3(0, 0, 0), v3(0.035f, 0.035f, dist), &cRot);
                }
              }
              prevPoleTop = poleTop;
              hasPrevPole = true;
            }
          }
        }
      }

      // Traffic lights & road signs at major intersections
      if (isMajor && pi == 0 && r.ptCount >= 2) {
        V3 tlPos = v3(a.x + nx * (roadHalfW + 0.9f), 0.0f, a.z + nz * (roadHalfW + 0.9f));
        if (!insideAnyBuilding(map, tlPos.x, tlPos.z, 1.8f) && !isOnAnyRoad(tlPos.x, tlPos.z, 0.55f)) {
          outProps.push_back({PROP_TRAFFIC_LIGHT, tlPos, yaw, 1.0f});
        }
      }
      if (r.cls == ROAD_TRUNK && pi % 5 == 0) {
        V3 barPos = v3(a.x + nx * (roadHalfW + 0.65f), 0.0f, a.z + nz * (roadHalfW + 0.65f));
        if (!isOnAnyRoad(barPos.x, barPos.z, 0.35f)) outProps.push_back({PROP_BARRIER, barPos, yaw, 1.0f});
      }
      if (r.cls <= ROAD_TERTIARY && pi % 6 == 1) {
        V3 signPos = v3(a.x - nx * (roadHalfW + 0.8f), 0.0f, a.z - nz * (roadHalfW + 0.8f));
        if (!insideAnyBuilding(map, signPos.x, signPos.z, 1.5f) && !isOnAnyRoad(signPos.x, signPos.z, 0.55f)) {
          outProps.push_back({PROP_ROAD_SIGN, signPos, yaw, 1.0f});
        }
      }
    }
  }

  // Build bridges from map.bridgeSegs so visual deck matches map.roadSurfaceY() 100%
  for (size_t bi = 0; bi < map.bridgeSegs.size(); bi++) {
    const BridgeSeg& seg = map.bridgeSegs[bi];
    float dx = seg.bx - seg.ax, dz = seg.bz - seg.az;
    float segLen = std::sqrt(dx * dx + dz * dz);
    if (segLen < 0.3f) continue;
    float yaw = std::atan2(dx, dz);
    float midY = (seg.ya + seg.yb) * 0.5f;
    float dy = seg.yb - seg.ya;
    float len3d = std::sqrt(segLen * segLen + dy * dy);
    float pitch = -std::atan2(dy, segLen);
    M4 rot = matMul(matTranslate(v3((seg.ax + seg.bx) * 0.5f, midY, (seg.az + seg.bz) * 0.5f)),
                    matMul(matRotY(yaw), matRotX(pitch)));
    if (seg.elevated) {
      brBuilder.setMaterial(mat::concrete({0.52f, 0.53f, 0.54f}));
      brBuilder.addBox(v3(0, -0.275f, 0), v3(seg.halfW * 2.10f, 0.55f, len3d + 0.4f), &rot);
      if (seg.ya > 1.2f && (bi % 2 == 0)) {
        brBuilder.setMaterial(mat::concrete({0.58f, 0.58f, 0.56f}));
        brBuilder.addCylinder(v3(seg.ax, 0.0f, seg.az), 0.75f, 0.65f, seg.ya - 0.1f, 8);
      }
    }
    brBuilder.setMaterial(mat::steel());
    brBuilder.addBox(v3(-seg.halfW, 0.42f, 0), v3(0.18f, 0.80f, len3d), &rot);
    brBuilder.addBox(v3(seg.halfW, 0.42f, 0), v3(0.18f, 0.80f, len3d), &rot);
  }

  outPowerLines.computeBounds();
  outBridges.computeBounds();
}

}  // namespace pp
