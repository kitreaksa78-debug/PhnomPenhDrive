#include "mesh_character.h"

#include <cmath>

namespace pp {
namespace {

M4 rotXYZ(V3 e) {
  return matMul(matRotY(e.y), matMul(matRotX(e.x), matRotZ(e.z)));
}

}  // namespace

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

  const PbrMat skinM = mat::skin({0.74f, 0.56f, 0.42f});
  const PbrMat hairM = mat::fabric({0.09f, 0.08f, 0.07f});
  const PbrMat eyeM  = mat::darkTrim();
  const PbrMat shirtM = mat::fabric({0.20f, 0.34f, 0.24f});
  const PbrMat jacketM = mat::fabric({0.05f, 0.05f, 0.06f});  // black leather jacket, like the reference
  const PbrMat pantsM = mat::fabric({0.18f, 0.24f, 0.34f});
  const PbrMat shoeM  = mat::darkTrim();

  for (int l = 0; l < LOD_COUNT; l++) {
    int seg = (l == LOD0) ? 10 : (l == LOD1 ? 8 : (l == LOD2 ? 6 : 4));
    int sphS = (l == LOD0) ? 10 : (l == LOD1 ? 8 : 5);

    // Pelvis (denim hips)
    {
      MeshBuilder mb(boneMeshes[BONE_PELVIS].lods[l]);
      mb.setMaterial(pantsM);
      mb.addBeveledBox(v3(0, 0.02f, 0), v3(0.32f, 0.18f, 0.21f), l <= LOD1 ? 0.03f : 0.0f);
    }

    // Spine (lower torso / shirt)
    {
      MeshBuilder mb(boneMeshes[BONE_SPINE].lods[l]);
      mb.setMaterial(shirtM);
      mb.addBeveledBox(v3(0, 0.10f, 0), v3(0.31f, 0.22f, 0.20f), l <= LOD1 ? 0.025f : 0.0f);
    }

    // Chest (jacket & shoulders)
    {
      MeshBuilder mb(boneMeshes[BONE_CHEST].lods[l]);
      mb.setMaterial(jacketM);
      mb.addBeveledBox(v3(0, 0.12f, 0), v3(0.38f, 0.26f, 0.23f), l <= LOD1 ? 0.035f : 0.0f);
      if (l <= LOD1) {
        // Open jacket lapels revealing shirt
        mb.setMaterial(shirtM);
        mb.addBox(v3(0, 0.12f, 0.105f), v3(0.12f, 0.24f, 0.03f));
        // Front chest flag: red / blue / red bands with a white temple block
        {
          const float fz = 0.118f, fx = -0.095f;
          mb.setMaterial(mat::fabric({0.82f, 0.12f, 0.14f}));
          mb.addBox(v3(fx, 0.165f, fz), v3(0.13f, 0.035f, 0.012f));  // top red
          mb.addBox(v3(fx, 0.125f, fz), v3(0.13f, 0.035f, 0.012f));  // bottom red
          mb.setMaterial(mat::fabric({0.06f, 0.24f, 0.68f}));
          mb.addBox(v3(fx, 0.145f, fz), v3(0.13f, 0.045f, 0.012f));  // blue middle
          mb.setMaterial(mat::concrete({0.95f, 0.95f, 0.95f}));
          mb.addBox(v3(fx, 0.145f, fz + 0.002f), v3(0.05f, 0.04f, 0.012f));  // white temple
        }
        // Back Cambodian flag patch (blue-red-blue horizontal bands + white 3-tower Angkor Wat)
        const float bz = -0.118f;
        mb.setMaterial(mat::fabric({0.04f, 0.20f, 0.64f}));
        mb.addBox(v3(0, 0.175f, bz), v3(0.16f, 0.026f, 0.012f));  // top blue
        mb.addBox(v3(0, 0.085f, bz), v3(0.16f, 0.026f, 0.012f));  // bottom blue
        mb.setMaterial(mat::fabric({0.84f, 0.10f, 0.14f}));
        mb.addBox(v3(0, 0.130f, bz), v3(0.16f, 0.064f, 0.012f));  // center red
        mb.setMaterial(mat::concrete({0.96f, 0.96f, 0.98f}));
        mb.addBox(v3(0, 0.125f, bz - 0.004f), v3(0.068f, 0.024f, 0.008f));  // Angkor base
        mb.addBox(v3(0, 0.144f, bz - 0.004f), v3(0.016f, 0.020f, 0.008f));  // center tower
        mb.addBox(v3(-0.022f, 0.139f, bz - 0.004f), v3(0.012f, 0.014f, 0.008f));
        mb.addBox(v3(0.022f, 0.139f, bz - 0.004f), v3(0.012f, 0.014f, 0.008f));
      }
    }

    // Neck
    {
      MeshBuilder mb(boneMeshes[BONE_NECK].lods[l]);
      mb.setMaterial(skinM);
      mb.addCylinder(v3(0, 0, 0), 0.056f, 0.052f, 0.09f, seg);
    }

    // Head + facial features (cranium, jaw, nose bridge, brow, ears, hair)
    {
      MeshBuilder mb(boneMeshes[BONE_HEAD].lods[l]);
      mb.setMaterial(skinM);
      mb.addEllipsoid(v3(0, 0.11f, 0.01f), v3(0.095f, 0.118f, 0.108f), sphS, sphS);
      if (l <= LOD1) {
        // Jawline & nose
        mb.addBeveledBox(v3(0, 0.04f, 0.045f), v3(0.11f, 0.07f, 0.08f), 0.02f);
        mb.addBox(v3(0, 0.10f, 0.115f), v3(0.024f, 0.048f, 0.035f));
        // Eyes
        mb.setMaterial(eyeM);
        mb.addBox(v3(-0.035f, 0.125f, 0.105f), v3(0.022f, 0.014f, 0.015f));
        mb.addBox(v3(0.035f, 0.125f, 0.105f), v3(0.022f, 0.014f, 0.015f));
        // Ears
        mb.setMaterial(skinM);
        mb.addBox(v3(-0.098f, 0.105f, 0.0f), v3(0.018f, 0.045f, 0.025f));
        mb.addBox(v3(0.098f, 0.105f, 0.0f), v3(0.018f, 0.045f, 0.025f));
      }
      // Hair cap
      mb.setMaterial(hairM);
      mb.addEllipsoid(v3(0, 0.158f, -0.006f), v3(0.097f, 0.072f, 0.104f), sphS, sphS);
    }

    // Arms & hands (Left & Right)
    for (int side = 0; side < 2; side++) {
      int uArm = (side == 0) ? BONE_L_UPPER_ARM : BONE_R_UPPER_ARM;
      int fArm = (side == 0) ? BONE_L_FOREARM : BONE_R_FOREARM;
      int hand = (side == 0) ? BONE_L_HAND : BONE_R_HAND;
      float sx = (side == 0) ? -1.0f : 1.0f;

      {
        MeshBuilder mb(boneMeshes[uArm].lods[l]);
        mb.setMaterial(jacketM);
        mb.addCylinder(v3(0, -0.28f, 0), 0.052f, 0.064f, 0.29f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[fArm].lods[l]);
        mb.setMaterial(jacketM);
        mb.addCylinder(v3(0, -0.25f, 0), 0.042f, 0.052f, 0.25f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[hand].lods[l]);
        mb.setMaterial(skinM);
        // Palm
        mb.addBeveledBox(v3(0, -0.055f, 0), v3(0.045f, 0.095f, 0.075f), 0.012f);
        if (l == LOD0) {
          // Thumb & fingers block
          mb.addBox(v3(-sx * 0.020f, -0.045f, 0.045f), v3(0.022f, 0.045f, 0.022f));
          mb.addBox(v3(0, -0.115f, 0.0f), v3(0.036f, 0.055f, 0.068f));
        }
      }
    }

    // Legs & feet (Left & Right)
    for (int side = 0; side < 2; side++) {
      int thigh = (side == 0) ? BONE_L_THIGH : BONE_R_THIGH;
      int shin  = (side == 0) ? BONE_L_SHIN  : BONE_R_SHIN;
      int foot  = (side == 0) ? BONE_L_FOOT  : BONE_R_FOOT;

      {
        MeshBuilder mb(boneMeshes[thigh].lods[l]);
        mb.setMaterial(pantsM);
        mb.addCylinder(v3(0, -0.43f, 0), 0.072f, 0.092f, 0.44f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[shin].lods[l]);
        mb.setMaterial(pantsM);
        mb.addCylinder(v3(0, -0.42f, 0), 0.054f, 0.072f, 0.42f, seg);
      }
      {
        MeshBuilder mb(boneMeshes[foot].lods[l]);
        mb.setMaterial(shoeM);
        // Sneaker upper + crisp white rubber sole
        mb.addBeveledBox(v3(0, -0.028f, 0.055f), v3(0.095f, 0.056f, 0.23f),
                         l <= LOD1 ? 0.016f : 0.0f);
        if (l <= LOD1) {
          mb.setMaterial(mat::concrete({0.92f, 0.92f, 0.94f}));
          mb.addBox(v3(0, -0.062f, 0.055f), v3(0.098f, 0.018f, 0.235f));
        }
      }
    }
  }

  for (int b = 0; b < BONE_COUNT; b++) {
    boneMeshes[b].name = "char_bone";
    for (int l = 0; l < LOD_COUNT; l++) {
      boneMeshes[b].lods[l].computeBounds();
    }
  }
}

void CharacterRig::evaluatePose(CharAnimState state, float phase, const M4& rootTransform,
                                std::array<M4, BONE_COUNT>& outWorldMats) const {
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
      poses[BONE_L_SHIN].rotEuler.x = 0.25f + std::max(0.0f, -s) * 0.35f;
      poses[BONE_R_SHIN].rotEuler.x = 0.25f + std::max(0.0f, s) * 0.35f;
      poses[BONE_L_UPPER_ARM].rotEuler = {-2.2f + c * 0.8f, 0.0f, -0.35f - s * 0.25f};
      poses[BONE_R_UPPER_ARM].rotEuler = {-2.2f - c * 0.8f, 0.0f, 0.35f + s * 0.25f};
      poses[BONE_L_FOREARM].rotEuler.x = -0.45f;
      poses[BONE_R_FOREARM].rotEuler.x = -0.45f;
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

  for (int i = 0; i < BONE_COUNT; i++) {
    V3 off = bones[i].restOffset;
    if (i == BONE_PELVIS) off += pelvisOffset;
    M4 local = matMul(matTranslate(off), rotXYZ(poses[i].rotEuler));
    if (bones[i].parent < 0) {
      outWorldMats[i] = matMul(rootTransform, local);
    } else {
      outWorldMats[i] = matMul(outWorldMats[bones[i].parent], local);
    }
  }
}

void CharacterRig::emitPosedMesh(MeshData& out, int lod, CharAnimState state, float phase,
                                 const M4& rootTransform, V3 shirtColor, V3 pantsColor) const {
  int l = std::max(0, std::min(lod, LOD_COUNT - 1));
  std::array<M4, BONE_COUNT> worldMats;
  evaluatePose(state, phase, rootTransform, worldMats);

  PbrMat shirtM = mat::fabric(shirtColor);
  PbrMat pantsM = mat::fabric(pantsColor);

  for (int b = 0; b < BONE_COUNT; b++) {
    const PbrMat* ov = nullptr;
    if (b == BONE_SPINE || b == BONE_CHEST || b == BONE_L_UPPER_ARM ||
        b == BONE_L_FOREARM || b == BONE_R_UPPER_ARM || b == BONE_R_FOREARM) {
      ov = &shirtM;
    } else if (b == BONE_PELVIS || b == BONE_L_THIGH || b == BONE_L_SHIN ||
               b == BONE_R_THIGH || b == BONE_R_SHIN) {
      ov = &pantsM;
    }
    out.appendTransformed(boneMeshes[b].lods[l], worldMats[b], ov);
  }
}

}  // namespace pp
