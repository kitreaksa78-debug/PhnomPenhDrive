// Rigged 3D Human Character with 17-bone skeleton, clothing/skin PBR meshes,
// LOD0-LOD3, and procedural animation states (Idle, Walk, Run, Jump, Drive).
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

struct CharacterRig {
  std::array<Bone, BONE_COUNT> bones;
  // Per-bone 3D sub-meshes at LOD0..LOD3 (bound in bone-local space).
  std::array<LODGroup, BONE_COUNT> boneMeshes;

  void build();

  // Evaluates world-space bone matrices for a given animation state and phase [0..2pi].
  void evaluatePose(CharAnimState state, float phase, const M4& rootTransform,
                    std::array<M4, BONE_COUNT>& outWorldMats) const;

  // Appends the posed 3D character mesh into `out` at the requested LOD level.
  void emitPosedMesh(MeshData& out, int lod, CharAnimState state, float phase,
                     const M4& rootTransform, V3 shirtColor, V3 pantsColor) const;
};

}  // namespace pp
