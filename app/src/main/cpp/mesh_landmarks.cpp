#include "mesh_landmarks.h"

#include <algorithm>
#include <cmath>

namespace pp {
namespace {

void buildIndependenceMonument(LODGroup& grp) {
  grp.name = "IndependenceMonument";
  grp.lodDistances[0] = 65.0f;
  grp.lodDistances[1] = 160.0f;
  grp.lodDistances[2] = 320.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int segs = (l == LOD0) ? 16 : (l == LOD1 ? 12 : (l == LOD2 ? 8 : 6));

    // Stepped circular/octagonal plinth & fountain basin
    mb.setMaterial(mat::stone({0.74f, 0.70f, 0.64f}));
    mb.addCylinder(v3(0, 0.0f, 0), 16.0f, 15.5f, 0.8f, segs);
    mb.addCylinder(v3(0, 0.8f, 0), 10.5f, 9.8f, 1.4f, segs);

    // 4 Angkorian staircase/column pedestals at cardinal directions
    mb.setMaterial(mat::terracotta());
    if (l <= LOD2) {
      for (int k = 0; k < 4; k++) {
        M4 rot = matRotY(k * 1.5707963f);
        mb.addBeveledBox(v3(0, 3.2f, 5.2f), v3(3.0f, 3.4f, 2.8f), 0.12f, &rot);
      }
    }

    // 5-tiered Angkorian lotus-bud tower (20 m tall)
    float baseY = 2.2f;
    float tierH = 2.6f;
    for (int t = 0; t < 5; t++) {
      float scale = 1.0f - t * 0.16f;
      float w = 7.4f * scale;
      mb.setMaterial(mat::terracotta());
      mb.addBeveledBox(v3(0, baseY + tierH * 0.5f, 0), v3(w, tierH * 0.82f, w),
                       l <= LOD1 ? 0.15f : 0.0f);
      // Lotus-petal cornice overhang
      mb.setMaterial(mat::stone({0.78f, 0.54f, 0.42f}));
      mb.addBeveledBox(v3(0, baseY + tierH * 0.90f, 0), v3(w * 1.14f, tierH * 0.22f, w * 1.14f),
                       l <= LOD1 ? 0.10f : 0.0f);
      // Corner naga finials on LOD0/LOD1
      if (l <= LOD1) {
        mb.setMaterial(mat::gold());
        for (float sx : {-1.0f, 1.0f}) {
          for (float sz : {-1.0f, 1.0f}) {
            mb.addCylinder(v3(sx * w * 0.52f, baseY + tierH, sz * w * 0.52f),
                           0.22f * scale, 0.04f, 0.85f * scale, 6);
          }
        }
      }
      baseY += tierH;
    }

    // Crown lotus-bud spire
    mb.setMaterial(mat::gold());
    mb.addCylinder(v3(0, baseY, 0), 1.35f, 0.08f, 4.2f, segs);

    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 10.0f, 0}, {10.0f, 10.0f, 10.0f}};
}

void buildRoyalPalace(LODGroup& grp) {
  grp.name = "RoyalPalace";
  grp.lodDistances[0] = 80.0f;
  grp.lodDistances[1] = 180.0f;
  grp.lodDistances[2] = 350.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // Perimeter compound wall with golden coping
    mb.setMaterial(mat::concrete({0.92f, 0.86f, 0.66f}));
    mb.addBox(v3(0, 1.8f, 26.0f), v3(46.0f, 3.6f, 0.8f));
    mb.addBox(v3(0, 1.8f, -26.0f), v3(46.0f, 3.6f, 0.8f));
    mb.addBox(v3(-23.0f, 1.8f, 0), v3(0.8f, 3.6f, 52.0f));
    mb.addBox(v3(23.0f, 1.8f, 0), v3(0.8f, 3.6f, 52.0f));

    // Elevated Throne Hall plinth
    mb.setMaterial(mat::stone({0.88f, 0.84f, 0.76f}));
    mb.addBeveledBox(v3(0, 1.2f, 0), v3(22.0f, 2.4f, 34.0f), 0.15f);

    // Main Throne Hall body + colonnade pillars
    mb.setMaterial(mat::concrete({0.95f, 0.92f, 0.82f}));
    mb.addBox(v3(0, 5.6f, 0), v3(16.0f, 6.4f, 28.0f));

    if (l <= LOD1) {
      mb.setMaterial(mat::gold());
      for (int i = -4; i <= 4; i++) {
        float pz = i * 3.1f;
        mb.addCylinder(v3(-9.2f, 2.4f, pz), 0.34f, 0.28f, 6.4f, 8);
        mb.addCylinder(v3(9.2f, 2.4f, pz), 0.34f, 0.28f, 6.4f, 8);
      }
    }

    // 3-tiered golden Khmer pitched roofs
    for (int t = 0; t < 3; t++) {
      float s = 1.0f - t * 0.22f;
      mb.setMaterial(mat::gold());
      mb.addGableRoof(v3(0, 8.8f + t * 2.4f, 0), 18.5f * s, 30.0f * s, 3.0f * s, 0.6f);
    }

    // Central goldenprasat spire
    mb.setMaterial(mat::gold());
    mb.addCylinder(v3(0, 14.5f, 0), 2.1f, 0.12f, 11.5f, l <= LOD1 ? 12 : 6);

    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 6.0f, 0}, {23.0f, 6.0f, 26.0f}};
}

void buildWatPhnom(LODGroup& grp) {
  grp.name = "WatPhnom";
  grp.lodDistances[0] = 75.0f;
  grp.lodDistances[1] = 175.0f;
  grp.lodDistances[2] = 340.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int segs = (l == LOD0) ? 16 : (l == LOD1 ? 12 : 8);

    // Landscaped 24m tree-lined hill mound
    mb.setMaterial(mat::foliage({0.22f, 0.44f, 0.18f}));
    mb.addCylinder(v3(0, 0, 0), 34.0f, 16.0f, 14.0f, segs);

    // Grand east ceremonial staircase + naga balustrades
    if (l <= LOD2) {
      mb.setMaterial(mat::stone({0.72f, 0.68f, 0.62f}));
      for (int step = 0; step < (l == LOD0 ? 10 : 5); step++) {
        float t = static_cast<float>(step) / (l == LOD0 ? 10 : 5);
        mb.addBox(v3(15.0f + (1.0f - t) * 16.0f, t * 13.5f, 0),
                  v3(3.4f, 1.5f, 5.2f));
      }
    }

    // Octagonal Stupa (Chedi) on hill summit
    std::vector<std::pair<float, float>> stupaProfile = {
        {6.2f, 14.0f}, {5.6f, 16.5f}, {4.4f, 18.5f},
        {3.8f, 22.0f}, {2.4f, 26.5f}, {0.9f, 33.0f}, {0.12f, 39.0f}};
    mb.setMaterial(mat::stone({0.88f, 0.85f, 0.78f}));
    mb.addLathe(v3(-3.0f, 0, 0), stupaProfile, segs);

    // Viharn temple hall beside the stupa
    mb.setMaterial(mat::concrete({0.94f, 0.90f, 0.80f}));
    mb.addBox(v3(7.0f, 16.5f, 0), v3(9.0f, 5.0f, 14.0f));
    mb.setMaterial(mat::terracotta());
    mb.addGableRoof(v3(7.0f, 19.0f, 0), 9.4f, 14.4f, 3.2f, 0.5f);

    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 12.0f, 0}, {34.0f, 12.0f, 34.0f}};
}

void buildCentralMarket(LODGroup& grp) {
  grp.name = "CentralMarket";
  grp.lodDistances[0] = 85.0f;
  grp.lodDistances[1] = 190.0f;
  grp.lodDistances[2] = 360.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int segs = (l == LOD0) ? 20 : (l == LOD1 ? 14 : 8);
    V3 artDecoYellow = {0.92f, 0.78f, 0.36f};

    // Central octagonal rotunda base
    mb.setMaterial(mat::concrete(artDecoYellow));
    mb.addCylinder(v3(0, 0, 0), 21.0f, 20.5f, 10.5f, segs);

    // Iconic stepped Art Deco dome
    std::vector<std::pair<float, float>> domeProfile = {
        {20.5f, 10.5f}, {19.2f, 13.5f}, {15.5f, 17.5f},
        {9.5f, 20.8f},  {3.2f, 22.5f},  {0.2f, 24.5f}};
    mb.setMaterial(mat::concrete({0.95f, 0.84f, 0.44f}));
    mb.addLathe(v3(0, 0, 0), domeProfile, segs);

    // 4 radiating market wings
    for (int w = 0; w < 4; w++) {
      M4 rot = matRotY(w * 1.5707963f);
      mb.setMaterial(mat::concrete(artDecoYellow));
      mb.addBeveledBox(v3(0, 4.8f, 26.0f), v3(14.0f, 9.6f, 22.0f), 0.25f, &rot);
      mb.setMaterial(mat::terracotta());
      mb.addGableRoof(v3(0, 9.6f, 26.0f), 14.2f, 22.2f, 2.8f, 0.4f, &rot);
      // Entrance colonnade
      if (l <= LOD1) {
        mb.setMaterial(mat::stone({0.94f, 0.90f, 0.78f}));
        for (float px : {-5.0f, 0.0f, 5.0f}) {
          mb.addBox(v3(px, 4.5f, 37.3f), v3(1.1f, 9.0f, 1.1f), &rot);
        }
      }
    }

    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 10.0f, 0}, {38.0f, 10.0f, 38.0f}};
}

void buildOlympicStadium(LODGroup& grp) {
  grp.name = "OlympicStadium";
  grp.lodDistances[0] = 100.0f;
  grp.lodDistances[1] = 220.0f;
  grp.lodDistances[2] = 420.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int segs = (l == LOD0) ? 24 : (l == LOD1 ? 16 : 10);

    // Green pitch floor
    mb.setMaterial(mat::foliage({0.18f, 0.54f, 0.20f}));
    mb.addBox(v3(0, 0.15f, 0), v3(52.0f, 0.3f, 84.0f));

    // Stepped concrete seating bowl (4 perimeter grandstands)
    mb.setMaterial(mat::concrete({0.74f, 0.72f, 0.68f}));
    for (int tier = 0; tier < (l <= LOD1 ? 3 : 1); tier++) {
      float h = 4.0f + tier * 3.8f;
      float off = 32.0f + tier * 5.0f;
      mb.addBox(v3(-off, h * 0.5f, 0), v3(6.5f, h, 96.0f + tier * 10.0f));
      mb.addBox(v3(off, h * 0.5f, 0), v3(6.5f, h, 96.0f + tier * 10.0f));
      mb.addBox(v3(0, h * 0.5f, -50.0f - tier * 5.0f), v3(68.0f + tier * 10.0f, h, 6.5f));
      mb.addBox(v3(0, h * 0.5f, 50.0f + tier * 5.0f), v3(68.0f + tier * 10.0f, h, 6.5f));
    }

    // Cantilevered west grandstand roof canopy
    mb.setMaterial(mat::steel());
    mb.addBeveledBox(v3(-40.0f, 18.0f, 0), v3(18.0f, 1.2f, 86.0f), 0.2f);

    // 4 Floodlight towers
    if (l <= LOD2) {
      for (float sx : {-44.0f, 44.0f}) {
        for (float sz : {-54.0f, 54.0f}) {
          mb.setMaterial(mat::steel());
          mb.addCylinder(v3(sx, 0, sz), 1.1f, 0.6f, 34.0f, segs > 8 ? 8 : 6);
          mb.setMaterial(mat::headlight());
          mb.addBox(v3(sx, 34.5f, sz), v3(4.5f, 2.2f, 1.2f));
        }
      }
    }

    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 8.0f, 0}, {46.0f, 8.0f, 58.0f}};
}

void buildRiversideColonial(LODGroup& grp) {
  grp.name = "RiversideColonial";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // 3-story French-colonial shophouse block
    mb.setMaterial(mat::concrete({0.88f, 0.80f, 0.58f}));
    mb.addBeveledBox(v3(0, 5.5f, 0), v3(14.0f, 11.0f, 22.0f), 0.12f);

    // Ground floor arcade pillars & 3D balconies
    if (l <= LOD1) {
      mb.setMaterial(mat::stone({0.92f, 0.88f, 0.78f}));
      for (int i = -2; i <= 2; i++) {
        mb.addBox(v3(7.6f, 1.9f, i * 4.5f), v3(0.7f, 3.8f, 0.7f));
      }
      // 2nd & 3rd floor balconies
      mb.addBeveledBox(v3(7.5f, 4.0f, 0), v3(1.6f, 0.35f, 21.0f), 0.05f);
      mb.addBeveledBox(v3(7.5f, 7.6f, 0), v3(1.6f, 0.35f, 21.0f), 0.05f);
      // 3D shutters & windows
      mb.setMaterial(mat::wood({0.18f, 0.42f, 0.24f}));
      for (int f = 1; f <= 2; f++) {
        for (int i = -2; i <= 2; i++) {
          mb.addBox(v3(7.05f, 1.8f + f * 3.6f, i * 4.5f), v3(0.18f, 1.8f, 1.4f));
        }
      }
    }
    mb.setMaterial(mat::terracotta());
    mb.addGableRoof(v3(0, 11.0f, 0), 14.4f, 22.4f, 3.2f, 0.5f);
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 6.0f, 0}, {7.5f, 6.0f, 11.2f}};
}

void buildTraditionalHouse(LODGroup& grp) {
  grp.name = "KhmerTraditionalHouse";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // Timber stilts (2.4 m high)
    mb.setMaterial(mat::wood({0.34f, 0.20f, 0.10f}));
    for (float sx : {-3.6f, 0.0f, 3.6f}) {
      for (float sz : {-4.8f, 0.0f, 4.8f}) {
        mb.addCylinder(v3(sx, 0, sz), 0.22f, 0.18f, 2.5f, l <= LOD1 ? 8 : 5);
      }
    }
    // Raised wooden floor deck & veranda
    mb.addBeveledBox(v3(0, 2.65f, 0), v3(8.4f, 0.3f, 11.6f), 0.04f);
    // Wooden house cabin
    mb.setMaterial(mat::wood({0.48f, 0.30f, 0.16f}));
    mb.addBeveledBox(v3(0, 4.3f, -0.6f), v3(7.2f, 3.0f, 8.8f), 0.05f);
    // Steep Khmer clay-tile gable roof
    mb.setMaterial(mat::terracotta());
    mb.addGableRoof(v3(0, 5.8f, -0.6f), 7.6f, 9.4f, 3.4f, 0.65f);
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 3.5f, 0}, {4.2f, 3.5f, 5.8f}};
}

void buildModernSkyscraper(LODGroup& grp) {
  grp.name = "PhnomPenhSkyscraper";
  grp.lodDistances[0] = 90.0f;
  grp.lodDistances[1] = 210.0f;
  grp.lodDistances[2] = 420.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // Podium base
    mb.setMaterial(mat::stone({0.32f, 0.34f, 0.38f}));
    mb.addBeveledBox(v3(0, 9.0f, 0), v3(32.0f, 18.0f, 32.0f), 0.25f);

    // Tapered glass curtain-wall tower (140 m dragon-back inspired silhouette)
    mb.setMaterial(mat::glass());
    mb.addBeveledBox(v3(0, 58.0f, 0), v3(22.0f, 82.0f, 22.0f), 0.35f);
    mb.addBeveledBox(v3(0, 112.0f, 2.0f), v3(15.0f, 32.0f, 15.0f), 0.30f);

    // Exterior steel mullions & setback fins
    if (l <= LOD1) {
      mb.setMaterial(mat::steel());
      for (int y = 24; y <= 96; y += 12) {
        mb.addBox(v3(0, static_cast<float>(y), 0), v3(22.6f, 0.45f, 22.6f));
      }
      mb.setMaterial(mat::neonSign({0.25f, 0.72f, 1.0f}));
      mb.addBox(v3(0, 128.5f, 2.0f), v3(15.4f, 0.8f, 15.4f));
    }

    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 60.0f, 0}, {16.0f, 60.0f, 16.0f}};
}



void buildVattanacCapital(LODGroup& grp) {
  grp.name = "VattanacCapital";
  grp.lodDistances[0] = 120.0f;
  grp.lodDistances[1] = 280.0f;
  grp.lodDistances[2] = 600.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // Podium lifestyle mall base
    mb.setMaterial(mat::stone({0.36f, 0.38f, 0.42f}));
    mb.addBeveledBox(v3(0, 9.0f, 0), v3(40.0f, 18.0f, 34.0f), 0.30f);

    // Signature dragon-back curved tiered glass tower (187m)
    mb.setMaterial(mat::glass());
    mb.addBeveledBox(v3(0, 56.0f, 0.0f), v3(28.0f, 78.0f, 24.0f), 0.45f);
    mb.addBeveledBox(v3(2.0f, 118.0f, 0.0f), v3(22.0f, 52.0f, 20.0f), 0.40f);
    mb.addBeveledBox(v3(5.0f, 160.0f, 0.0f), v3(15.0f, 36.0f, 16.0f), 0.35f);

    if (l <= LOD1) {
      mb.setMaterial(mat::steel());
      for (int y = 26; y <= 170; y += 14) {
        mb.addBox(v3(y > 95 ? 2.0f : 0.0f, static_cast<float>(y), 0.0f),
                  v3(y > 140 ? 15.6f : (y > 95 ? 22.6f : 28.6f), 0.55f, y > 95 ? 20.6f : 24.6f));
      }
      // Illuminated sky-bar crown & spire
      mb.setMaterial(mat::neonSign({0.30f, 0.80f, 1.0f}));
      mb.addBox(v3(5.0f, 179.0f, 0.0f), v3(15.5f, 1.1f, 16.5f));
      mb.setMaterial(mat::gold());
      mb.addCylinder(v3(6.0f, 179.5f, 0.0f), 0.9f, 0.25f, 10.0f, 8);
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 80.0f, 0}, {20.0f, 80.0f, 17.0f}};
}

void buildNationalMuseum(LODGroup& grp) {
  grp.name = "NationalMuseum";
  grp.lodDistances[0] = 90.0f;
  grp.lodDistances[1] = 200.0f;
  grp.lodDistances[2] = 420.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // Signature terracotta-red Khmer courtyard museum
    mb.setMaterial(mat::terracotta());
    mb.addBeveledBox(v3(0, 4.5f, 0), v3(46.0f, 9.0f, 34.0f), 0.15f);
    // Warm sandstone base plinth
    mb.setMaterial(mat::stone({0.78f, 0.68f, 0.54f}));
    mb.addBox(v3(0, 0.6f, 0), v3(48.0f, 1.2f, 36.0f));
    // Steep red clay-tile roofs & central Khmer spire
    mb.setMaterial(mat::terracotta());
    mb.addGableRoof(v3(0, 9.0f, 0), 47.0f, 35.0f, 5.2f, 0.9f);
    mb.setMaterial(mat::gold());
    mb.addCylinder(v3(0, 14.0f, 0), 1.8f, 0.2f, 8.5f, l <= LOD1 ? 10 : 6);
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 5.0f, 0}, {24.0f, 5.0f, 18.0f}};
}

void buildNagaWorld(LODGroup& grp) {
  grp.name = "NagaWorld";
  grp.lodDistances[0] = 110.0f;
  grp.lodDistances[1] = 240.0f;
  grp.lodDistances[2] = 500.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    // Grand cream-and-gold podium & twin hotel wings
    mb.setMaterial(mat::concrete({0.94f, 0.88f, 0.74f}));
    mb.addBeveledBox(v3(0, 8.0f, 0), v3(66.0f, 16.0f, 38.0f), 0.25f);
    mb.setMaterial(mat::glass());
    mb.addBeveledBox(v3(-16.0f, 34.0f, 0), v3(24.0f, 38.0f, 22.0f), 0.25f);
    mb.addBeveledBox(v3(16.0f, 38.0f, 0), v3(24.0f, 46.0f, 22.0f), 0.25f);
    if (l <= LOD1) {
      mb.setMaterial(mat::gold());
      mb.addBox(v3(0, 16.2f, 19.2f), v3(40.0f, 1.8f, 0.8f));
      mb.addBox(v3(-16.0f, 53.5f, 0), v3(24.6f, 1.2f, 22.6f));
      mb.addBox(v3(16.0f, 61.5f, 0), v3(24.6f, 1.2f, 22.6f));
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 25.0f, 0}, {33.0f, 25.0f, 19.0f}};
}

void buildAeonMall(LODGroup& grp) {
  grp.name = "AeonMall";
  grp.lodDistances[0] = 110.0f;
  grp.lodDistances[1] = 240.0f;
  grp.lodDistances[2] = 480.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::concrete({0.92f, 0.93f, 0.95f}));
    mb.addBeveledBox(v3(0, 11.0f, 0), v3(68.0f, 22.0f, 48.0f), 0.30f);
    mb.setMaterial(mat::glass());
    mb.addBox(v3(0, 11.0f, 24.1f), v3(44.0f, 16.0f, 0.6f));
    if (l <= LOD1) {
      mb.setMaterial(mat::neonSign({0.85f, 0.20f, 0.58f})); // signature Aeon magenta band
      mb.addBox(v3(0, 20.5f, 24.4f), v3(36.0f, 1.4f, 0.5f));
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 11.0f, 0}, {34.0f, 11.0f, 24.0f}};
}

void buildKohPichTower(LODGroup& grp) {
  grp.name = "KohPichTower";
  grp.lodDistances[0] = 120.0f;
  grp.lodDistances[1] = 280.0f;
  grp.lodDistances[2] = 600.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::stone({0.30f, 0.34f, 0.40f}));
    mb.addBeveledBox(v3(0, 7.0f, 0), v3(36.0f, 14.0f, 36.0f), 0.25f);
    mb.setMaterial(mat::glass());
    mb.addBeveledBox(v3(-8.5f, 68.0f, 0), v3(14.0f, 108.0f, 18.0f), 0.30f);
    mb.addBeveledBox(v3(8.5f, 76.0f, 0), v3(14.0f, 124.0f, 18.0f), 0.30f);
    if (l <= LOD1) {
      mb.setMaterial(mat::steel());
      mb.addBox(v3(0, 56.0f, 0), v3(20.0f, 3.2f, 12.0f)); // skybridge
      mb.setMaterial(mat::neonSign({0.25f, 0.92f, 0.78f}));
      mb.addBox(v3(8.5f, 138.5f, 0), v3(14.4f, 1.0f, 18.4f));
    }
    grp.lods[l].computeBounds();
  }
  grp.collision = {{0, 60.0f, 0}, {18.0f, 60.0f, 18.0f}};
}

void buildCambodianFlag(LODGroup& grp) {
  grp.name = "CambodianFlag";
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    mb.setMaterial(mat::steel());
    mb.addCylinder(v3(0, 0, 0), 0.12f, 0.08f, 9.5f, l <= LOD1 ? 8 : 5);
    // Blue-Red-Blue Cambodian flag with white Angkor center emblem
    mb.setMaterial(mat::fabric({0.02f, 0.18f, 0.56f}));
    mb.addBox(v3(1.1f, 8.95f, 0), v3(2.2f, 0.35f, 0.04f));
    mb.addBox(v3(1.1f, 7.65f, 0), v3(2.2f, 0.35f, 0.04f));
    mb.setMaterial(mat::fabric({0.82f, 0.10f, 0.14f}));
    mb.addBox(v3(1.1f, 8.30f, 0), v3(2.2f, 0.95f, 0.04f));
    if (l <= LOD1) {
      mb.setMaterial(mat::concrete({0.95f, 0.95f, 0.95f}));
      mb.addBox(v3(1.1f, 8.30f, 0), v3(0.55f, 0.45f, 0.06f));
    }
    grp.lods[l].computeBounds();
  }
}

}  // namespace

// Forested mountain: a lathe-shaped rocky body with tree clusters on the slopes.
// Surface height at radius r follows the same profile used for the lathe.
static float mountainSurfaceY(float r) {
  const float R = 260.0f, H = 215.0f;
  float t = std::min(std::max(r / R, 0.0f), 1.0f);
  return H * (1.0f - std::pow(t, 1.6f));
}

void buildForestMountain(LODGroup& grp) {
  grp.name = "ForestMountain";
  grp.lodDistances[0] = 700.0f;
  grp.lodDistances[1] = 1300.0f;
  grp.lodDistances[2] = 1900.0f;

  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(grp.lods[l]);
    int segs = (l == LOD0) ? 14 : (l == LOD1 ? 10 : (l == LOD2 ? 7 : 6));

    // Rocky body (greenish stone so it reads as forested hill from afar)
    mb.setMaterial(mat::stone({0.42f, 0.46f, 0.34f}));
    mb.addLathe(v3(0, 0, 0),
                {{260.0f, 0.0f}, {222.0f, 40.0f}, {168.0f, 110.0f},
                 {96.0f, 168.0f}, {44.0f, 200.0f}, {0.0f, 215.0f}},
                segs);

    // Tree clusters on the slopes (none at the lowest LOD)
    int treeCount = (l == LOD0) ? 90 : (l == LOD1 ? 45 : (l == LOD2 ? 20 : 0));
    if (treeCount > 0) {
      int tSl = (l == LOD0) ? 8 : 5;
      int tSt = (l == LOD0) ? 6 : 4;
      mb.setMaterial(mat::foliage({0.14f, 0.36f, 0.13f}));
      for (int i = 0; i < treeCount; i++) {
        float ang = i * 2.399963f;                    // golden-angle spread
        float rr = 40.0f + 200.0f * std::sqrt((i + 0.5f) / treeCount);
        float y = mountainSurfaceY(rr) + 4.0f;
        float rad = 7.0f + (i % 5) * 1.2f;
        mb.addEllipsoid(v3(std::cos(ang) * rr * 0.92f, y, std::sin(ang) * rr * 0.92f),
                        v3(rad * 0.9f, rad * 1.3f, rad * 0.9f), tSl, tSt);
      }
    }
  }
}

struct LandmarkSpec {
  double lat;
  double lon;
  float yaw;
  void (*builder)(LODGroup&);
  // Footprint for clearing overlapping OSM buildings (0 = do not clear).
  float clearHalfX;
  float clearHalfZ;
  bool clearCircular;
};

static const LandmarkSpec kLandmarkSpecs[] = {
    {11.5564, 104.9282, 0.0f,  buildIndependenceMonument, 16.5f, 16.5f, true},
    {11.5637, 104.9313, 0.15f, buildRoyalPalace,          24.0f, 27.0f, false},
    {11.5761, 104.9231, 0.0f,  buildWatPhnom,             34.0f, 34.0f, true},
    {11.5696, 104.9212, 0.0f,  buildCentralMarket,        38.5f, 38.5f, false},
    {11.5586, 104.9122, 0.0f,  buildOlympicStadium,       47.0f, 59.0f, false},
    {11.5685, 104.9325, 0.08f, buildRiversideColonial,     8.5f, 12.0f, false},
    {11.5520, 104.9340, 0.45f, buildTraditionalHouse,      5.0f,  6.5f, false},
    {11.5480, 104.9200,-0.30f, buildTraditionalHouse,      5.0f,  6.5f, false},
    {11.5732, 104.9196, 0.10f, buildModernSkyscraper,     17.0f, 17.0f, false},
    {11.5515, 104.9180,-0.20f, buildModernSkyscraper,     17.0f, 17.0f, false},
    {11.5590, 104.9300, 0.30f, buildModernSkyscraper,     17.0f, 17.0f, false},
    {11.5540, 104.9260,-0.10f, buildModernSkyscraper,     17.0f, 17.0f, false},
    {11.5612, 104.9248, 0.05f, buildModernSkyscraper,     17.0f, 17.0f, false},
    {11.5575, 104.9345, 0.00f, buildTraditionalHouse,      5.0f,  6.5f, false},
    // GTA V-style Mountain Region at the NW edge of the map (completely outside city streets!)
    {11.5880, 104.8975, 0.00f, buildForestMountain,        0.0f,  0.0f, false},
    {11.5902, 104.8998, 0.85f, buildForestMountain,        0.0f,  0.0f, false},
    {11.5862, 104.8955, 1.70f, buildForestMountain,        0.0f,  0.0f, false},
    {11.5895, 104.8958, 2.40f, buildForestMountain,        0.0f,  0.0f, false},
    {11.5567, 104.9287, 0.20f, buildCambodianFlag,         0.0f,  0.0f, false},
    {11.5655, 104.9322, 0.10f, buildCambodianFlag,         0.0f,  0.0f, false},
    {11.5680, 104.9328, 0.10f, buildCambodianFlag,         0.0f,  0.0f, false},
    {11.5734, 104.9189, 0.05f, buildVattanacCapital,       22.0f, 19.0f, false},
    {11.5658, 104.9291, 0.12f, buildNationalMuseum,        25.0f, 19.0f, false},
    {11.5553, 104.9377, 0.08f, buildNagaWorld,             34.0f, 20.0f, false},
    {11.5475, 104.9328, 0.02f, buildAeonMall,              35.0f, 25.0f, false},
    {11.5535, 104.9435, 0.15f, buildKohPichTower,          19.0f, 19.0f, false},
};

static bool pointInLandmarkFootprint(float px, float pz, float lx, float lz,
                                     float yaw, float hx, float hz, bool circular) {
  const float dx = px - lx;
  const float dz = pz - lz;
  if (circular) {
    return dx * dx + dz * dz <= hx * hx;
  }
  const float c = std::cos(-yaw);
  const float s = std::sin(-yaw);
  const float rx = dx * c - dz * s;
  const float rz = dx * s + dz * c;
  return std::fabs(rx) <= hx && std::fabs(rz) <= hz;
}

size_t removeLandmarkOverlappingBuildings(const Game& game, MapData& map) {
  if (map.buildings.empty()) return 0;

  struct Zone {
    float x, z, yaw, hx, hz;
    bool circular;
  };
  std::vector<Zone> zones;
  for (const auto& s : kLandmarkSpecs) {
    if (s.clearHalfX <= 0.0f || s.clearHalfZ <= 0.0f) continue;
    float lx = 0.0f, lz = 0.0f;
    game.worldFromLatLon(s.lat, s.lon, &lx, &lz);
    zones.push_back({lx, lz, s.yaw, s.clearHalfX, s.clearHalfZ, s.clearCircular});
  }

  std::vector<Building> kept;
  kept.reserve(map.buildings.size());
  size_t removed = 0;

  for (const Building& b : map.buildings) {
    const uint32_t n = b.ptCount;
    if (n < 3) {
      kept.push_back(b);
      continue;
    }
    float cx = 0.0f, cz = 0.0f;
    for (uint32_t k = 0; k < n; k++) {
      const RoadPt& p = map.buildPts[b.firstPt + k];
      cx += p.x;
      cz += p.z;
    }
    cx /= static_cast<float>(n);
    cz /= static_cast<float>(n);

    bool overlap = false;
    for (const Zone& z : zones) {
      if (pointInLandmarkFootprint(cx, cz, z.x, z.z, z.yaw, z.hx, z.hz, z.circular)) {
        overlap = true;
        break;
      }
      for (uint32_t k = 0; k < n; k++) {
        const RoadPt& p = map.buildPts[b.firstPt + k];
        if (pointInLandmarkFootprint(p.x, p.z, z.x, z.z, z.yaw, z.hx, z.hz, z.circular)) {
          overlap = true;
          break;
        }
      }
      if (overlap) break;
      if (pointInPolygon(map.buildPts, b.firstPt, n, z.x, z.z)) {
        overlap = true;
        break;
      }
    }

    if (overlap) {
      removed++;
    } else {
      kept.push_back(b);
    }
  }

  if (removed > 0) {
    map.buildings.swap(kept);
    map.grid.build(map.buildings, map.buildPts, 50.0f);
  }
  return removed;
}

void LandmarkLibrary::buildAll(const Game& game) {
  landmarks_.clear();

  landmarks_.reserve(sizeof(kLandmarkSpecs) / sizeof(kLandmarkSpecs[0]));
  for (const auto& s : kLandmarkSpecs) {
    LandmarkInstance inst;
    inst.lat = s.lat;
    inst.lon = s.lon;
    inst.yaw = s.yaw;
    game.worldFromLatLon(s.lat, s.lon, &inst.worldPos.x, &inst.worldPos.z);
    inst.worldPos.y = 0.0f;
    s.builder(inst.lodGroup);
    landmarks_.push_back(std::move(inst));
  }
}

}  // namespace pp
