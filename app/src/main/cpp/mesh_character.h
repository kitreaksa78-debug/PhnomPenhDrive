// Rigged 3D Human Character with 17-bone skeleton, 100 distinct procedural variants
// (body proportions, 10 hairstyles/headgear, 5 outfit/accessory styles, skin/clothing palettes),
// LOD0-LOD3, and procedural animation states (Idle, Walk, Run, Jump, Drive, Swim).
#pragma once

#include <array>
#include <vector>

#include "mesh_system.h"

namespace pp {

enum BoneId {
  BONE_PELVIS = 0,
  BONE_SPINE,
  BONE_CHEST,
  BONE_NECK,
  BONE_HEAD,
  BONE_L_UPPER_ARM,
  BONE_L_FOREARM,
  BONE_L_HAND,
  BONE_R_UPPER_ARM,
  BONE_R_FOREARM,
  BONE_R_HAND,
  BONE_L_THIGH,
  BONE_L_SHIN,
  BONE_L_FOOT,
  BONE_R_THIGH,
  BONE_R_SHIN,
  BONE_R_FOOT,
  BONE_COUNT
};

enum CharAnimState {
  ANIM_IDLE = 0,
  ANIM_WALK = 1,
  ANIM_RUN = 2,
  ANIM_JUMP = 3,
  ANIM_DRIVE = 4,
  ANIM_SWIM = 5
};

struct Bone {
  int parent = -1;
  V3 restOffset = {0, 0, 0};  // Local offset from parent joint
};

struct BonePose {
  V3 rotEuler = {0, 0, 0};    // Local XYZ rotation (radians)
};

struct HumanVariant {
  float heightScale = 1.0f;
  float widthScale = 1.0f;
  int hairStyle = 0;   // 0..9 (fade, side-part, bob, long, ponytail, spiky, curly, cap, sunhat, helmet)
  int topStyle = 0;    // 0..4 (tshirt, polo, jacket, hoodie, backpack)
  bool hasGlasses = false;
  V3 skinColor = {0.74f, 0.56f, 0.42f};
  V3 hairColor = {0.09f, 0.08f, 0.07f};
  V3 shirtColor = {0.20f, 0.34f, 0.24f};
  V3 jacketColor = {0.08f, 0.09f, 0.11f};
  V3 pantsColor = {0.18f, 0.24f, 0.34f};
  V3 shoeColor = {0.12f, 0.12f, 0.13f};
};

// Returns one of 100 distinct deterministic human presets (variantId wrapped to 0..99).
HumanVariant getHumanVariant(int variantId);

struct RealHumanVert {
  float x, y, z;
  float nx, ny, nz;
  float u, v;
  uint8_t bone;
  uint8_t weight;
};

struct RealHumanLod {
  std::vector<RealHumanVert> verts;
  std::vector<uint16_t> indices;
};

struct CharacterRig {
  static constexpr int kHairStyles = 10;
  static constexpr int kTopStyles = 5;

  std::array<Bone, BONE_COUNT> bones;
  // Per-bone 3D sub-meshes at LOD0..LOD3 (bound in bone-local space).
  std::array<LODGroup, BONE_COUNT> boneMeshes;
  std::array<LODGroup, kHairStyles> hairMeshes;
  std::array<LODGroup, kTopStyles> topExtraMeshes;
  LODGroup glassesMesh;
  std::vector<RealHumanLod> realLods_;
  std::vector<std::vector<RealHumanLod>> realPack_;

  void build();
  bool loadRealMesh(const uint8_t* data, size_t size);
  bool loadRealPack(const uint8_t* data, size_t size);
  bool hasRealPack() const { return !realPack_.empty(); }
  bool hasRealMesh() const { return !realPack_.empty() || !realLods_.empty(); }

  // Evaluates world-space bone matrices for a given animation state and phase [0..2pi].
  void evaluatePose(CharAnimState state, float phase, const M4& rootTransform,
                    std::array<M4, BONE_COUNT>& outWorldMats,
                    float heightScale = 1.0f, float widthScale = 1.0f) const;

  // Appends the posed 3D character mesh into `out` at the requested LOD level using one of 100 variants.
  void emitPosedMesh(MeshData& out, int lod, CharAnimState state, float phase,
                     const M4& rootTransform, int variantId) const;
};

}  // namespace pp
