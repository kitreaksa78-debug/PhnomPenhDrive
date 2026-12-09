#include "mesh_character.h"
#include <cstring>

#include <algorithm>
#include <cmath>

namespace pp {
inline V3 lerpf3(V3 a, V3 b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
namespace {

M4 rotXYZ(V3 e) {
  return matMul(matRotY(e.y), matMul(matRotX(e.x), matRotZ(e.z)));
}

// Sentinel roughness tags so emitPosedMesh can recolor skin/shirt/pants/shoes per variant in O(V).
constexpr float kTagSkin   = 0.561f;
constexpr float kTagShirt  = 0.861f;
constexpr float kTagJacket = 0.781f;
constexpr float kTagPants  = 0.881f;
constexpr float kTagShoe   = 0.581f;
constexpr float kTagHair   = 0.741f;

bool approxTag(float r, float tag) {
  return std::fabs(r - tag) < 0.002f;
}

void appendRecolored(MeshData& out, const MeshData& src, const M4& xform,
                     const HumanVariant& v, bool recolorHair = false) {
  if (src.empty()) return;
  const uint32_t base = static_cast<uint32_t>(out.vertices.size());
  out.vertices.reserve(out.vertices.size() + src.vertices.size());
  for (const VertexPBR& sv : src.vertices) {
    VertexPBR dv = sv;
    V3 p = matTransformPoint(xform, v3(sv.px, sv.py, sv.pz));
    V3 n = matTransformDir(xform, v3(sv.nx, sv.ny, sv.nz));
    dv.px = p.x; dv.py = p.y; dv.pz = p.z;
    dv.nx = n.x; dv.ny = n.y; dv.nz = n.z;
    if (approxTag(sv.rough, kTagSkin)) {
      dv.r = v.skinColor.x; dv.g = v.skinColor.y; dv.b = v.skinColor.z;
    } else if (approxTag(sv.rough, kTagShirt)) {
      dv.r = v.shirtColor.x; dv.g = v.shirtColor.y; dv.b = v.shirtColor.z;
    } else if (approxTag(sv.rough, kTagJacket)) {
      dv.r = v.jacketColor.x; dv.g = v.jacketColor.y; dv.b = v.jacketColor.z;
    } else if (approxTag(sv.rough, kTagPants)) {
      dv.r = v.pantsColor.x; dv.g = v.pantsColor.y; dv.b = v.pantsColor.z;
    } else if (approxTag(sv.rough, kTagShoe)) {
      dv.r = v.shoeColor.x; dv.g = v.shoeColor.y; dv.b = v.shoeColor.z;
    } else if (recolorHair && approxTag(sv.rough, kTagHair)) {
      dv.r = v.hairColor.x; dv.g = v.hairColor.y; dv.b = v.hairColor.z;
    }
    out.vertices.push_back(dv);
  }
  out.indices.reserve(out.indices.size() + src.indices.size());
  for (uint32_t idx : src.indices) {
    out.indices.push_back(base + idx);
  }
}

}  // namespace

HumanVariant getHumanVariant(int variantId) {
  int id = ((variantId % 100) + 100) % 100;

  static const V3 kSkins[6] = {
      {0.78f, 0.60f, 0.46f}, {0.72f, 0.53f, 0.39f}, {0.64f, 0.46f, 0.33f},
      {0.84f, 0.68f, 0.56f}, {0.52f, 0.36f, 0.25f}, {0.42f, 0.28f, 0.20f},
  };
  static const V3 kHairs[7] = {
      {0.07f, 0.06f, 0.06f}, {0.14f, 0.10f, 0.08f}, {0.24f, 0.16f, 0.10f},
      {0.46f, 0.34f, 0.18f}, {0.35f, 0.35f, 0.36f}, {0.10f, 0.10f, 0.12f},
      {0.28f, 0.12f, 0.09f},
  };
  static const V3 kShirts[16] = {
      {0.88f, 0.88f, 0.90f}, {0.16f, 0.32f, 0.62f}, {0.74f, 0.16f, 0.16f},
      {0.18f, 0.44f, 0.28f}, {0.86f, 0.64f, 0.14f}, {0.14f, 0.15f, 0.18f},
      {0.52f, 0.22f, 0.44f}, {0.20f, 0.52f, 0.58f}, {0.82f, 0.40f, 0.18f},
      {0.44f, 0.48f, 0.34f}, {0.68f, 0.26f, 0.32f}, {0.28f, 0.34f, 0.46f},
      {0.78f, 0.72f, 0.56f}, {0.12f, 0.24f, 0.36f}, {0.56f, 0.30f, 0.20f},
      {0.34f, 0.22f, 0.48f},
  };
  static const V3 kJackets[8] = {
      {0.07f, 0.07f, 0.09f}, {0.16f, 0.20f, 0.28f}, {0.26f, 0.18f, 0.12f},
      {0.14f, 0.26f, 0.18f}, {0.42f, 0.12f, 0.12f}, {0.24f, 0.25f, 0.27f},
      {0.32f, 0.28f, 0.20f}, {0.12f, 0.18f, 0.32f},
  };
  static const V3 kPants[10] = {
      {0.14f, 0.20f, 0.34f}, {0.10f, 0.11f, 0.13f}, {0.28f, 0.26f, 0.24f},
      {0.42f, 0.36f, 0.26f}, {0.20f, 0.28f, 0.44f}, {0.22f, 0.24f, 0.20f},
      {0.16f, 0.14f, 0.14f}, {0.32f, 0.24f, 0.18f}, {0.24f, 0.30f, 0.34f},
      {0.48f, 0.46f, 0.42f},
  };
  static const V3 kShoes[5] = {
      {0.10f, 0.10f, 0.11f}, {0.82f, 0.82f, 0.84f}, {0.32f, 0.20f, 0.12f},
      {0.16f, 0.24f, 0.42f}, {0.58f, 0.16f, 0.16f},
  };

  HumanVariant v;
  v.heightScale = 0.91f + ((id * 17) % 19) * 0.01f;  // 0.91 .. 1.09 m multiplier
  v.widthScale  = 0.88f + ((id * 23) % 15) * 0.018f; // 0.88 .. 1.13 build width
  v.hairStyle   = (id * 7 + id / 10) % CharacterRig::kHairStyles;
  v.topStyle    = (id * 3 + id / 7) % CharacterRig::kTopStyles;
  v.hasGlasses  = ((id * 11) % 5) == 0;
  v.skinColor   = kSkins[(id * 5) % 6];
  v.hairColor   = kHairs[(id * 3) % 7];
  v.shirtColor  = kShirts[(id * 13) % 16];
  v.jacketColor = (v.topStyle == 0 || v.topStyle == 1) ? v.shirtColor : kJackets[(id * 9) % 8];
  v.pantsColor  = kPants[(id * 7) % 10];
  v.shoeColor   = kShoes[(id * 11) % 5];
  return v;
}

void CharacterRig::build() {
  // 17-bone human skeleton (~1.76 m total standing height, pelvis at y = 0.94 m)
  bones[BONE_PELVIS]      = {-1, {0.0f, 0.94f, 0.0f}};
  bones[BONE_SPINE]       = {BONE_PELVIS, {0.0f, 0.12f, 0.0f}};
  bones[BONE_CHEST]       = {BONE_SPINE,  {0.0f, 0.20f, 0.0f}};
  bones[BONE_NECK]        = {BONE_CHEST,  {0.0f, 0.24f, 0.0f}};
  bones[BONE_HEAD]        = {BONE_NECK,   {0.0f, 0.08f, 0.0f}};

  bones[BONE_L_UPPER_ARM] = {BONE_CHEST,  {-0.21f, 0.19f, 0.0f}};
  bones[BONE_L_FOREARM]   = {BONE_L_UPPER_ARM, {0.0f, -0.28f, 0.0f}};
  bones[BONE_L_HAND]      = {BONE_L_FOREARM,   {0.0f, -0.25f, 0.0f}};

  bones[BONE_R_UPPER_ARM] = {BONE_CHEST,  {0.21f, 0.19f, 0.0f}};
  bones[BONE_R_FOREARM]   = {BONE_R_UPPER_ARM, {0.0f, -0.28f, 0.0f}};
  bones[BONE_R_HAND]      = {BONE_R_FOREARM,   {0.0f, -0.25f, 0.0f}};

  bones[BONE_L_THIGH]     = {BONE_PELVIS, {-0.10f, -0.04f, 0.0f}};
  bones[BONE_L_SHIN]      = {BONE_L_THIGH, {0.0f, -0.43f, 0.0f}};
  bones[BONE_L_FOOT]      = {BONE_L_SHIN,  {0.0f, -0.42f, 0.0f}};

  bones[BONE_R_THIGH]     = {BONE_PELVIS, {0.10f, -0.04f, 0.0f}};
  bones[BONE_R_SHIN]      = {BONE_R_THIGH, {0.0f, -0.43f, 0.0f}};
  bones[BONE_R_FOOT]      = {BONE_R_SHIN,  {0.0f, -0.42f, 0.0f}};

  const PbrMat skinM   = {{0.74f, 0.56f, 0.42f}, kTagSkin,   0.0f, 0.96f, 0.0f};
  const PbrMat hairM   = {{0.09f, 0.08f, 0.07f}, kTagHair,   0.0f, 0.92f, 0.0f};
  const PbrMat eyeM    = {{0.09f, 0.09f, 0.10f}, 0.52f,      0.05f, 0.92f, 0.0f};
  const PbrMat shirtM  = {{0.20f, 0.34f, 0.24f}, kTagShirt,  0.0f, 0.92f, 0.0f};
  const PbrMat jacketM = {{0.05f, 0.05f, 0.06f}, kTagJacket, 0.0f, 0.92f, 0.0f};
  const PbrMat pantsM  = {{0.18f, 0.24f, 0.34f}, kTagPants,  0.0f, 0.92f, 0.0f};
  const PbrMat shoeM   = {{0.10f, 0.11f, 0.12f}, kTagShoe,   0.08f, 0.92f, 0.0f};

  for (int l = 0; l < LOD_COUNT; l++) {
    int seg = (l == LOD0) ? 10 : (l == LOD1 ? 8 : (l == LOD2 ? 6 : 4));
    int sphS = (l == LOD0) ? 10 : (l == LOD1 ? 8 : 5);

    // Pelvis
    {
      MeshBuilder mb(boneMeshes[BONE_PELVIS].lods[l]);
      mb.setMaterial(pantsM);
      mb.addBeveledBox(v3(0, 0.02f, 0), v3(0.32f, 0.18f, 0.21f), l <= LOD1 ? 0.03f : 0.0f);
    }

    // Spine (shirt waist)
    {
      MeshBuilder mb(boneMeshes[BONE_SPINE].lods[l]);
      mb.setMaterial(shirtM);
      mb.addBeveledBox(v3(0, 0.10f, 0), v3(0.31f, 0.22f, 0.20f), l <= LOD1 ? 0.025f : 0.0f);
    }

    // Chest (jacket/outerwear layer + shirt center)
    {
      MeshBuilder mb(boneMeshes[BONE_CHEST].lods[l]);
      mb.setMaterial(jacketM);
      mb.addBeveledBox(v3(0, 0.12f, 0), v3(0.38f, 0.26f, 0.23f), l <= LOD1 ? 0.035f : 0.0f);
      if (l <= LOD1) {
        mb.setMaterial(shirtM);
        mb.addBox(v3(0, 0.12f, 0.105f), v3(0.12f, 0.24f, 0.03f));
      }
    }

    // Neck
    {
      MeshBuilder mb(boneMeshes[BONE_NECK].lods[l]);
      mb.setMaterial(skinM);
      mb.addCylinder(v3(0, 0, 0), 0.056f, 0.052f, 0.09f, seg);
    }

    // Head + facial features (cranium, jaw, nose, eyes, brow, ears)
    {
      MeshBuilder mb(boneMeshes[BONE_HEAD].lods[l]);
      mb.setMaterial(skinM);
      mb.addEllipsoid(v3(0, 0.11f, 0.01f), v3(0.095f, 0.118f, 0.108f), sphS, sphS);
      if (l <= LOD1) {
        mb.addBeveledBox(v3(0, 0.04f, 0.045f), v3(0.11f, 0.07f, 0.08f), 0.02f);
        mb.addBox(v3(0, 0.10f, 0.115f), v3(0.024f, 0.048f, 0.035f));
        mb.setMaterial(eyeM);
        mb.addBox(v3(-0.035f, 0.125f, 0.105f), v3(0.022f, 0.014f, 0.015f));
        mb.addBox(v3(0.035f, 0.125f, 0.105f), v3(0.022f, 0.014f, 0.015f));
        mb.setMaterial(skinM);
        mb.addBox(v3(-0.098f, 0.11f, 0.01f), v3(0.020f, 0.048f, 0.035f));
        mb.addBox(v3(0.098f, 0.11f, 0.01f), v3(0.020f, 0.048f, 0.035f));
      }
    }

    // Arms
    for (int side = 0; side < 2; side++) {
      BoneId up  = (side == 0) ? BONE_L_UPPER_ARM : BONE_R_UPPER_ARM;
      BoneId fo  = (side == 0) ? BONE_L_FOREARM   : BONE_R_FOREARM;
      BoneId ha  = (side == 0) ? BONE_L_HAND      : BONE_R_HAND;
      {
        MeshBuilder mb(boneMeshes[up].lods[l]);
        mb.setMaterial(jacketM);
        mb.addCylinder(v3(0, -0.28f, 0), 0.052f, 0.064f, 0.28f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[fo].lods[l]);
        mb.setMaterial(skinM);
        mb.addCylinder(v3(0, -0.25f, 0), 0.040f, 0.050f, 0.25f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[ha].lods[l]);
        mb.setMaterial(skinM);
        mb.addBeveledBox(v3(0, -0.055f, 0.01f), v3(0.055f, 0.11f, 0.080f),
                         l <= LOD1 ? 0.015f : 0.0f);
      }
    }

    // Legs & Shoes
    for (int side = 0; side < 2; side++) {
      BoneId th = (side == 0) ? BONE_L_THIGH : BONE_R_THIGH;
      BoneId sh = (side == 0) ? BONE_L_SHIN  : BONE_R_SHIN;
      BoneId ft = (side == 0) ? BONE_L_FOOT  : BONE_R_FOOT;
      {
        MeshBuilder mb(boneMeshes[th].lods[l]);
        mb.setMaterial(pantsM);
        mb.addCylinder(v3(0, -0.43f, 0), 0.070f, 0.090f, 0.43f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[sh].lods[l]);
        mb.setMaterial(pantsM);
        mb.addCylinder(v3(0, -0.42f, 0), 0.050f, 0.070f, 0.42f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[ft].lods[l]);
        mb.setMaterial(shoeM);
        mb.addBeveledBox(v3(0, -0.035f, 0.055f), v3(0.095f, 0.070f, 0.23f),
                         l <= LOD1 ? 0.016f : 0.0f);
        if (l <= LOD1) {
          mb.setMaterial(mat::concrete({0.92f, 0.92f, 0.94f}));
          mb.addBox(v3(0, -0.062f, 0.055f), v3(0.098f, 0.018f, 0.235f));
        }
      }
    }

    // 10 Modular Hairstyles / Headgear (bound in BONE_HEAD space)
    for (int h = 0; h < kHairStyles; h++) {
      MeshBuilder mb(hairMeshes[h].lods[l]);
      mb.setMaterial(hairM);
      switch (h) {
        case 0:  // Short fade
          mb.addEllipsoid(v3(0, 0.165f, -0.005f), v3(0.098f, 0.068f, 0.106f), sphS, sphS);
          break;
        case 1:  // Side-parted swept hair
          mb.addEllipsoid(v3(0.01f, 0.175f, 0.005f), v3(0.104f, 0.072f, 0.112f), sphS, sphS);
          mb.addBeveledBox(v3(-0.04f, 0.195f, 0.05f), v3(0.12f, 0.04f, 0.08f), 0.012f);
          break;
        case 2:  // Bob cut
          mb.addEllipsoid(v3(0, 0.155f, -0.01f), v3(0.108f, 0.085f, 0.115f), sphS, sphS);
          mb.addBeveledBox(v3(-0.085f, 0.08f, -0.01f), v3(0.04f, 0.13f, 0.11f), 0.01f);
          mb.addBeveledBox(v3(0.085f, 0.08f, -0.01f), v3(0.04f, 0.13f, 0.11f), 0.01f);
          mb.addBeveledBox(v3(0, 0.07f, -0.08f), v3(0.18f, 0.14f, 0.05f), 0.01f);
          break;
        case 3:  // Long flowing hair
          mb.addEllipsoid(v3(0, 0.16f, -0.01f), v3(0.108f, 0.082f, 0.115f), sphS, sphS);
          mb.addBeveledBox(v3(0, -0.02f, -0.085f), v3(0.19f, 0.28f, 0.06f), 0.015f);
          break;
        case 4:  // High ponytail / bun
          mb.addEllipsoid(v3(0, 0.165f, -0.005f), v3(0.10f, 0.068f, 0.108f), sphS, sphS);
          mb.addEllipsoid(v3(0, 0.19f, -0.12f), v3(0.055f, 0.055f, 0.065f), sphS, sphS);
          break;
        case 5:  // Spiky modern hair
          mb.addEllipsoid(v3(0, 0.165f, -0.005f), v3(0.10f, 0.065f, 0.108f), sphS, sphS);
          if (l <= LOD1) {
            for (int k = -1; k <= 1; k++) {
              mb.addBox(v3(k * 0.04f, 0.22f, 0.02f - std::abs(k) * 0.02f), v3(0.032f, 0.055f, 0.04f));
            }
          }
          break;
        case 6:  // Curly voluminous hair
          mb.addEllipsoid(v3(0, 0.17f, -0.01f), v3(0.125f, 0.098f, 0.125f), sphS, sphS);
          break;
        case 7:  // Baseball cap
          mb.setMaterial(mat::fabric({0.14f, 0.28f, 0.56f}));
          mb.addEllipsoid(v3(0, 0.165f, 0.0f), v3(0.106f, 0.072f, 0.112f), sphS, sphS);
          mb.addBox(v3(0, 0.14f, 0.115f), v3(0.16f, 0.016f, 0.11f));
          break;
        case 8:  // Wide sunhat / Khmer farmer hat
          mb.setMaterial(mat::fabric({0.78f, 0.68f, 0.44f}));
          mb.addCylinder(v3(0, 0.16f, 0), 0.22f, 0.19f, 0.022f, seg);
          mb.addCylinder(v3(0, 0.18f, 0), 0.11f, 0.08f, 0.075f, seg);
          break;
        case 9:  // Moto helmet with dark glossy visor
        default:
          mb.setMaterial(mat::carPaint({0.82f, 0.18f, 0.14f}));
          mb.addEllipsoid(v3(0, 0.12f, 0.0f), v3(0.125f, 0.135f, 0.135f), sphS, sphS);
          mb.setMaterial(mat::glass());
          mb.addBox(v3(0, 0.115f, 0.118f), v3(0.16f, 0.068f, 0.035f));
          break;
      }
    }

    // 5 Torso / Accessory overlays (bound in BONE_CHEST space)
    for (int t = 0; t < kTopStyles; t++) {
      MeshBuilder mb(topExtraMeshes[t].lods[l]);
      switch (t) {
        case 0:  // Clean T-shirt (no extra bulk)
          break;
        case 1:  // Collared shirt / tie accent
          if (l <= LOD1) {
            mb.setMaterial(mat::concrete({0.92f, 0.92f, 0.94f}));
            mb.addBox(v3(-0.04f, 0.24f, 0.08f), v3(0.055f, 0.035f, 0.06f));
            mb.addBox(v3(0.04f, 0.24f, 0.08f), v3(0.055f, 0.035f, 0.06f));
          }
          break;
        case 2:  // Open jacket with Cambodian crest badge
          if (l <= LOD1) {
            mb.setMaterial(mat::fabric({0.82f, 0.12f, 0.14f}));
            mb.addBox(v3(-0.095f, 0.155f, 0.118f), v3(0.08f, 0.045f, 0.012f));
            mb.setMaterial(mat::fabric({0.06f, 0.24f, 0.68f}));
            mb.addBox(v3(-0.095f, 0.155f, 0.121f), v3(0.08f, 0.022f, 0.010f));
          }
          break;
        case 3:  // Hoodie with folded back hood
          mb.setMaterial(jacketM);
          mb.addBeveledBox(v3(0, 0.245f, -0.095f), v3(0.22f, 0.09f, 0.10f), 0.02f);
          break;
        case 4:  // Commuter / Student Backpack
        default:
          mb.setMaterial(mat::fabric({0.18f, 0.22f, 0.28f}));
          mb.addBeveledBox(v3(0, 0.09f, -0.17f), v3(0.28f, 0.34f, 0.14f), 0.03f);
          mb.setMaterial(mat::darkTrim());
          mb.addBox(v3(-0.11f, 0.12f, 0.115f), v3(0.035f, 0.24f, 0.02f));
          mb.addBox(v3(0.11f, 0.12f, 0.115f), v3(0.035f, 0.24f, 0.02f));
          break;
      }
    }

    // Sunglasses / Glasses (BONE_HEAD space)
    {
      MeshBuilder mb(glassesMesh.lods[l]);
      if (l <= LOD1) {
        mb.setMaterial(mat::darkTrim());
        mb.addBox(v3(-0.038f, 0.125f, 0.118f), v3(0.052f, 0.026f, 0.014f));
        mb.addBox(v3(0.038f, 0.125f, 0.118f), v3(0.052f, 0.026f, 0.014f));
        mb.addBox(v3(0.0f, 0.130f, 0.118f), v3(0.032f, 0.008f, 0.012f));
      }
    }
  }

  for (int b = 0; b < BONE_COUNT; b++) {
    boneMeshes[b].name = "char_bone";
    for (int l = 0; l < LOD_COUNT; l++) boneMeshes[b].lods[l].computeBounds();
  }
  for (int h = 0; h < kHairStyles; h++) {
    hairMeshes[h].name = "char_hair";
    for (int l = 0; l < LOD_COUNT; l++) hairMeshes[h].lods[l].computeBounds();
  }
  for (int t = 0; t < kTopStyles; t++) {
    topExtraMeshes[t].name = "char_top";
    for (int l = 0; l < LOD_COUNT; l++) topExtraMeshes[t].lods[l].computeBounds();
  }
  glassesMesh.name = "char_glasses";
  for (int l = 0; l < LOD_COUNT; l++) glassesMesh.lods[l].computeBounds();
}

void CharacterRig::evaluatePose(CharAnimState state, float phase, const M4& rootTransform,
                                std::array<M4, BONE_COUNT>& outWorldMats,
                                float heightScale, float widthScale) const {
  std::array<BonePose, BONE_COUNT> poses{};
  V3 pelvisOffset = {0, 0, 0};

  float s = std::sin(phase);
  float c = std::cos(phase);

  switch (state) {
    case ANIM_WALK: {
      pelvisOffset.y = std::fabs(s) * 0.035f;
      poses[BONE_SPINE].rotEuler.y = s * 0.08f;
      poses[BONE_L_THIGH].rotEuler.x = s * 0.52f;
      poses[BONE_R_THIGH].rotEuler.x = -s * 0.52f;
      poses[BONE_L_SHIN].rotEuler.x = std::max(0.0f, -c) * 0.55f;
      poses[BONE_R_SHIN].rotEuler.x = std::max(0.0f, c) * 0.55f;
      poses[BONE_L_UPPER_ARM].rotEuler.x = -s * 0.44f;
      poses[BONE_R_UPPER_ARM].rotEuler.x = s * 0.44f;
      poses[BONE_L_FOREARM].rotEuler.x = -0.25f - std::max(0.0f, -s) * 0.25f;
      poses[BONE_R_FOREARM].rotEuler.x = -0.25f - std::max(0.0f, s) * 0.25f;
      break;
    }
    case ANIM_RUN: {
      pelvisOffset.y = std::fabs(s) * 0.07f;
      poses[BONE_SPINE].rotEuler.x = 0.16f;
      poses[BONE_CHEST].rotEuler.x = 0.10f;
      poses[BONE_L_THIGH].rotEuler.x = s * 0.92f;
      poses[BONE_R_THIGH].rotEuler.x = -s * 0.92f;
      poses[BONE_L_SHIN].rotEuler.x = 0.25f + std::max(0.0f, -c) * 0.95f;
      poses[BONE_R_SHIN].rotEuler.x = 0.25f + std::max(0.0f, c) * 0.95f;
      poses[BONE_L_UPPER_ARM].rotEuler.x = -s * 0.85f;
      poses[BONE_R_UPPER_ARM].rotEuler.x = s * 0.85f;
      poses[BONE_L_FOREARM].rotEuler.x = -0.95f;
      poses[BONE_R_FOREARM].rotEuler.x = -0.95f;
      break;
    }
    case ANIM_JUMP: {
      pelvisOffset.y = 0.35f * std::max(0.0f, s);
      poses[BONE_L_THIGH].rotEuler.x = -0.55f;
      poses[BONE_R_THIGH].rotEuler.x = -0.35f;
      poses[BONE_L_SHIN].rotEuler.x = 0.85f;
      poses[BONE_R_SHIN].rotEuler.x = 0.65f;
      poses[BONE_L_UPPER_ARM].rotEuler = {-0.80f, 0.0f, -0.35f};
      poses[BONE_R_UPPER_ARM].rotEuler = {-0.80f, 0.0f, 0.35f};
      break;
    }
    case ANIM_DRIVE: {
      pelvisOffset.y = -0.32f;
      poses[BONE_SPINE].rotEuler.x = -0.10f;
      poses[BONE_L_THIGH].rotEuler.x = -1.35f;
      poses[BONE_R_THIGH].rotEuler.x = -1.35f;
      poses[BONE_L_SHIN].rotEuler.x = 1.30f;
      poses[BONE_R_SHIN].rotEuler.x = 1.30f;
      poses[BONE_L_UPPER_ARM].rotEuler = {-0.75f, 0.18f, 0.0f};
      poses[BONE_R_UPPER_ARM].rotEuler = {-0.75f, -0.18f, 0.0f};
      poses[BONE_L_FOREARM].rotEuler.x = -0.55f;
      poses[BONE_R_FOREARM].rotEuler.x = -0.55f;
      break;
    }
    case ANIM_SWIM: {
      pelvisOffset.y = std::sin(phase * 2.0f) * 0.04f;
      poses[BONE_PELVIS].rotEuler.x = 1.15f;
      poses[BONE_HEAD].rotEuler.x = -0.85f;
      poses[BONE_L_THIGH].rotEuler.x = s * 0.45f;
      poses[BONE_R_THIGH].rotEuler.x = -s * 0.45f;
      poses[BONE_L_UPPER_ARM].rotEuler = {-1.4f + s * 0.7f, 0, -0.4f};
      poses[BONE_R_UPPER_ARM].rotEuler = {-1.4f - s * 0.7f, 0, 0.4f};
      break;
    }
    case ANIM_IDLE:
    default: {
      poses[BONE_CHEST].rotEuler.x = std::sin(phase) * 0.02f;
      poses[BONE_L_UPPER_ARM].rotEuler.z = -0.06f;
      poses[BONE_R_UPPER_ARM].rotEuler.z = 0.06f;
      break;
    }
  }

  M4 scaledRoot = matMul(rootTransform, matScale(v3(widthScale, heightScale, widthScale)));
  for (int b = 0; b < BONE_COUNT; b++) {
    V3 off = bones[b].restOffset;
    if (b == BONE_PELVIS) off = off + pelvisOffset;
    M4 local = matMul(matTranslate(off), rotXYZ(poses[b].rotEuler));
    if (bones[b].parent < 0) {
      outWorldMats[b] = matMul(scaledRoot, local);
    } else {
      outWorldMats[b] = matMul(outWorldMats[bones[b].parent], local);
    }
  }
}


bool CharacterRig::loadRealMesh(const uint8_t* data, size_t size) {
  realLods_.clear();
  if (!data || size < 12 || std::memcmp(data, "PPMESH01", 8) != 0) return false;
  size_t off = 8;
  uint32_t lodCount = 0;
  std::memcpy(&lodCount, data + off, 4);
  off += 4;
  if (lodCount == 0 || lodCount > 4) return false;
  realLods_.resize(lodCount);
  for (uint32_t l = 0; l < lodCount; l++) {
    if (off + 8 > size) { realLods_.clear(); return false; }
    uint32_t vc = 0, ic = 0;
    std::memcpy(&vc, data + off, 4);
    std::memcpy(&ic, data + off + 4, 4);
    off += 8;
    const size_t vbytes = static_cast<size_t>(vc) * 36;
    const size_t ibytes = static_cast<size_t>(ic) * 2;
    if (off + vbytes + ibytes > size) { realLods_.clear(); return false; }
    realLods_[l].verts.resize(vc);
    for (uint32_t i = 0; i < vc; i++) {
      RealHumanVert& rv = realLods_[l].verts[i];
      std::memcpy(&rv.x, data + off + i * 36, 32);
      rv.bone = data[off + i * 36 + 32];
      rv.weight = data[off + i * 36 + 33];
    }
    off += vbytes;
    realLods_[l].indices.resize(ic);
    std::memcpy(realLods_[l].indices.data(), data + off, ibytes);
    off += ibytes;
  }
  return true;
}

bool CharacterRig::loadRealPack(const uint8_t* data, size_t size) {
  realPack_.clear();
  if (!data || size < 12 || std::memcmp(data, "PPPK0001", 8) != 0) return false;
  size_t off = 8;
  uint32_t count = 0;
  std::memcpy(&count, data + off, 4);
  off += 4;
  if (count == 0 || count > 256) return false;
  realPack_.resize(count);
  for (uint32_t m = 0; m < count; m++) {
    if (off + 4 > size) { realPack_.clear(); return false; }
    uint32_t lodCount = 0;
    std::memcpy(&lodCount, data + off, 4);
    off += 4;
    if (lodCount == 0 || lodCount > 4) { realPack_.clear(); return false; }
    realPack_[m].resize(lodCount);
    for (uint32_t l = 0; l < lodCount; l++) {
      if (off + 8 > size) { realPack_.clear(); return false; }
      uint32_t vc = 0, ic = 0;
      std::memcpy(&vc, data + off, 4);
      std::memcpy(&ic, data + off + 4, 4);
      off += 8;
      const size_t vbytes = static_cast<size_t>(vc) * 36;
      const size_t ibytes = static_cast<size_t>(ic) * 2;
      if (off + vbytes + ibytes > size) { realPack_.clear(); return false; }
      realPack_[m][l].verts.resize(vc);
      for (uint32_t i = 0; i < vc; i++) {
        RealHumanVert& rv = realPack_[m][l].verts[i];
        std::memcpy(&rv.x, data + off + i * 36, 32);
        rv.bone = data[off + i * 36 + 32];
        rv.weight = data[off + i * 36 + 33];
      }
      off += vbytes;
      realPack_[m][l].indices.resize(ic);
      std::memcpy(realPack_[m][l].indices.data(), data + off, ibytes);
      off += ibytes;
    }
  }
  return true;
}

void CharacterRig::emitPosedMesh(MeshData& out, int lod, CharAnimState state, float phase,
                                 const M4& rootTransform, int variantId) const {
  const HumanVariant hv = getHumanVariant(variantId);
  if (!realPack_.empty() || !realLods_.empty()) {
    const std::vector<RealHumanLod>& packLods = !realPack_.empty()
        ? realPack_[static_cast<size_t>(((variantId % static_cast<int>(realPack_.size())) + static_cast<int>(realPack_.size())) % static_cast<int>(realPack_.size()))]
        : realLods_;
    const int rl = std::min(std::max(lod, 0), static_cast<int>(packLods.size()) - 1);
    const RealHumanLod& src = packLods[rl];
    const float sw = std::sin(phase);

    const V3 lSh = { 0.175f, 1.40f, -0.02f};
    const V3 rSh = {-0.175f, 1.40f, -0.02f};
    const V3 lHp = { 0.095f, 0.88f,  0.00f};
    const V3 rHp = {-0.095f, 0.88f,  0.00f};

    float lArmX = 0.0f, rArmX = 0.0f;
    float lArmZ = -0.86f, rArmZ = 0.86f;
    float lLegX = 0.0f, rLegX = 0.0f;
    float bobY = 0.0f;
    float torsoLeanX = 0.0f;

    if (state == ANIM_IDLE) {
      lArmZ = -0.88f + std::sin(phase * 0.5f) * 0.02f;
      rArmZ =  0.88f - std::sin(phase * 0.5f) * 0.02f;
    } else if (state == ANIM_WALK) {
      lArmX =  sw * 0.42f;
      rArmX = -sw * 0.42f;
      lLegX = -sw * 0.45f;
      rLegX =  sw * 0.45f;
      bobY = std::fabs(sw) * 0.03f;
      torsoLeanX = 0.04f;
    } else if (state == ANIM_RUN) {
      lArmX =  sw * 0.78f;
      rArmX = -sw * 0.78f;
      lArmZ = -0.78f; rArmZ = 0.78f;
      lLegX = -sw * 0.75f;
      rLegX =  sw * 0.75f;
      bobY = std::fabs(sw) * 0.06f;
      torsoLeanX = 0.14f;
    } else if (state == ANIM_JUMP) {
      lArmX = -0.55f; rArmX = -0.55f;
      lArmZ = -0.35f; rArmZ =  0.35f;
      lLegX = -0.45f; rLegX =  0.25f;
    } else if (state == ANIM_DRIVE) {
      lArmX = -0.82f; rArmX = -0.82f;
      lArmZ = -0.68f; rArmZ =  0.68f;
      lLegX = -1.05f; rLegX = -1.05f;
      bobY = -0.24f;
      torsoLeanX = 0.08f;
    } else if (state == ANIM_SWIM) {
      lArmX = -1.20f + sw * 0.65f;
      rArmX = -1.20f - sw * 0.65f;
      lLegX =  sw * 0.35f; rLegX = -sw * 0.35f;
      torsoLeanX = 1.25f;
      bobY = 0.55f;
    }

    auto rotVec = [](V3 v, float ax, float az) -> V3 {
      const float cz = std::cos(az), sz = std::sin(az);
      float x1 = v.x * cz - v.y * sz;
      float y1 = v.x * sz + v.y * cz;
      float z1 = v.z;
      const float cx = std::cos(ax), sx = std::sin(ax);
      float y2 = y1 * cx - z1 * sx;
      float z2 = y1 * sx + z1 * cx;
      return {x1, y2, z2};
    };

    const M4 scaleRoot = matMul(rootTransform,
        matMul(matTranslate(v3(0.0f, bobY, 0.0f)),
               matScale(v3(hv.widthScale, hv.heightScale, hv.widthScale))));

    const int vid = ((variantId % 100) + 100) % 100;
    V3 shirtTint = {1.0f, 1.0f, 1.0f};
    V3 pantsTint = {1.0f, 1.0f, 1.0f};
    if (vid != 0 && realPack_.empty()) {
      shirtTint = {0.75f + hv.shirtColor.x * 0.95f,
                   0.75f + hv.shirtColor.y * 0.95f,
                   0.75f + hv.shirtColor.z * 0.95f};
      pantsTint = {0.55f + hv.pantsColor.x * 0.70f,
                   0.55f + hv.pantsColor.y * 0.70f,
                   0.55f + hv.pantsColor.z * 0.70f};
    }

    const uint32_t base = static_cast<uint32_t>(out.vertices.size());
    out.vertices.reserve(base + src.verts.size());
    for (const RealHumanVert& rv : src.verts) {
      V3 p = {rv.x, rv.y, rv.z};
      V3 n = {rv.nx, rv.ny, rv.nz};
      const float w = static_cast<float>(rv.weight) / 255.0f;
      if (rv.bone == 1) {
        V3 rp = lSh + rotVec(p - lSh, lArmX, lArmZ);
        V3 rn = rotVec(n, lArmX, lArmZ);
        p = lerpf3(p, rp, w); n = normalize(lerpf3(n, rn, w));
      } else if (rv.bone == 2) {
        V3 rp = rSh + rotVec(p - rSh, rArmX, rArmZ);
        V3 rn = rotVec(n, rArmX, rArmZ);
        p = lerpf3(p, rp, w); n = normalize(lerpf3(n, rn, w));
      } else if (rv.bone == 3) {
        V3 rp = lHp + rotVec(p - lHp, lLegX, 0.0f);
        V3 rn = rotVec(n, lLegX, 0.0f);
        p = lerpf3(p, rp, w); n = normalize(lerpf3(n, rn, w));
      } else if (rv.bone == 4) {
        V3 rp = rHp + rotVec(p - rHp, rLegX, 0.0f);
        V3 rn = rotVec(n, rLegX, 0.0f);
        p = lerpf3(p, rp, w); n = normalize(lerpf3(n, rn, w));
      }
      if (torsoLeanX != 0.0f) {
        const float cx = std::cos(torsoLeanX), sx = std::sin(torsoLeanX);
        float py = p.y - 0.88f, pz = p.z;
        p.y = 0.88f + py * cx - pz * sx;
        p.z = py * sx + pz * cx;
        float ny = n.y, nz = n.z;
        n.y = ny * cx - nz * sx;
        n.z = ny * sx + nz * cx;
      }

      V3 tint = {1.0f, 1.0f, 1.0f};
      if (vid != 0 && realPack_.empty()) {
        if (rv.y > 0.92f && rv.y < 1.44f && rv.bone == 0) tint = shirtTint;
        else if (rv.y <= 0.92f && rv.y > 0.12f) tint = pantsTint;
      }

      const V3 wp = matTransformPoint(scaleRoot, p);
      const V3 wn = matTransformDir(scaleRoot, n);
      VertexPBR vp = {wp.x, wp.y, wp.z, wn.x, wn.y, wn.z, rv.u, rv.v,
                      tint.x, tint.y, tint.z, 0.68f, 0.02f, 1.0f, 0.0f};
      out.vertices.push_back(vp);
    }
    out.indices.reserve(out.indices.size() + src.indices.size());
    for (uint16_t idx : src.indices) {
      out.indices.push_back(base + idx);
    }
    return;
  }

  int l = std::max(0, std::min(lod, static_cast<int>(LOD_COUNT) - 1));
  const HumanVariant& v = hv;

  std::array<M4, BONE_COUNT> worldMats;
  evaluatePose(state, phase, rootTransform, worldMats, v.heightScale, v.widthScale);

  for (int b = 0; b < BONE_COUNT; b++) {
    appendRecolored(out, boneMeshes[b].lods[l], worldMats[b], v, false);
  }
  appendRecolored(out, hairMeshes[v.hairStyle].lods[l], worldMats[BONE_HEAD], v, true);
  appendRecolored(out, topExtraMeshes[v.topStyle].lods[l], worldMats[BONE_CHEST], v, false);
  if (v.hasGlasses && v.hairStyle != 9) {
    appendRecolored(out, glassesMesh.lods[l], worldMats[BONE_HEAD], v, false);
  }
}

}  // namespace pp
