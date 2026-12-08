// Advanced 3D Mesh, PBR Material, and 4-Level LOD System for Phnom Penh Drive.
// Pure C++17, platform-independent (compiles for Android ES 3.0 and host verification).
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "core_math.h"

namespace pp {

// Additional rotation & transform helpers complementing core_math.h.
inline M4 matRotX(float a) {
  M4 r = matIdentity();
  float c = std::cos(a), s = std::sin(a);
  r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c;
  return r;
}

inline M4 matRotZ(float a) {
  M4 r = matIdentity();
  float c = std::cos(a), s = std::sin(a);
  r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c;
  return r;
}

inline V3 matTransformPoint(const M4& m, V3 p) {
  return v3(
      m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
      m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
      m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]);
}

inline V3 matTransformDir(const M4& m, V3 d) {
  return normalize(v3(
      m.m[0] * d.x + m.m[4] * d.y + m.m[8] * d.z,
      m.m[1] * d.x + m.m[5] * d.y + m.m[9] * d.z,
      m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z));
}

// PBR Vertex: 15 floats = 60 bytes, 4-byte aligned for OpenGL ES 3.0 VBOs.
struct VertexPBR {
  float px, py, pz;     // World/local position
  float nx, ny, nz;     // Surface normal
  float u, v;           // Unwrapped UV coordinates [0..1]
  float r, g, b;        // Albedo RGB
  float rough;          // Roughness [0.04..1.0]
  float metal;          // Metallic  [0.0..1.0]
  float ao;             // Baked ambient occlusion [0.0..1.0]
  float emissive;       // Emissive intensity [0.0..4.0]
};

struct PbrMat {
  V3 albedo = {0.8f, 0.8f, 0.8f};
  float rough = 0.6f;
  float metal = 0.0f;
  float ao = 1.0f;
  float emissive = 0.0f;
};

namespace mat {
inline PbrMat carPaint(V3 rgb) { return {rgb, 0.16f, 0.42f, 1.0f, 0.0f}; }
inline PbrMat chrome() { return {{0.88f, 0.90f, 0.92f}, 0.10f, 0.96f, 1.0f, 0.0f}; }
inline PbrMat darkTrim() { return {{0.10f, 0.11f, 0.12f}, 0.58f, 0.08f, 0.92f, 0.0f}; }
inline PbrMat tireRubber() { return {{0.08f, 0.08f, 0.09f}, 0.86f, 0.0f, 0.82f, 0.0f}; }
inline PbrMat alloyRim() { return {{0.72f, 0.74f, 0.78f}, 0.22f, 0.88f, 0.95f, 0.0f}; }
inline PbrMat glass() { return {{0.16f, 0.24f, 0.30f}, 0.06f, 0.15f, 1.0f, 0.0f}; }
inline PbrMat interiorSeat() { return {{0.18f, 0.16f, 0.15f}, 0.75f, 0.0f, 0.70f, 0.0f}; }
inline PbrMat headlight() { return {{1.0f, 0.96f, 0.84f}, 0.08f, 0.10f, 1.0f, 2.2f}; }
inline PbrMat brakeLight() { return {{0.95f, 0.10f, 0.08f}, 0.12f, 0.10f, 1.0f, 1.8f}; }
inline PbrMat concrete(V3 rgb = {0.58f, 0.56f, 0.53f}) { return {rgb, 0.84f, 0.0f, 0.94f, 0.0f}; }
inline PbrMat asphalt() { return {{0.15f, 0.15f, 0.16f}, 0.88f, 0.0f, 0.95f, 0.0f}; }
inline PbrMat gold() { return {{0.94f, 0.74f, 0.22f}, 0.22f, 0.92f, 1.0f, 0.0f}; }
inline PbrMat terracotta() { return {{0.68f, 0.30f, 0.20f}, 0.76f, 0.0f, 0.94f, 0.0f}; }
inline PbrMat wood(V3 rgb = {0.42f, 0.26f, 0.14f}) { return {rgb, 0.74f, 0.0f, 0.92f, 0.0f}; }
inline PbrMat stone(V3 rgb = {0.66f, 0.62f, 0.55f}) { return {rgb, 0.82f, 0.0f, 0.92f, 0.0f}; }
inline PbrMat foliage(V3 rgb = {0.16f, 0.42f, 0.14f}) { return {rgb, 0.72f, 0.0f, 0.88f, 0.0f}; }
inline PbrMat bark() { return {{0.30f, 0.22f, 0.16f}, 0.90f, 0.0f, 0.86f, 0.0f}; }
inline PbrMat skin(V3 rgb = {0.72f, 0.54f, 0.40f}) { return {rgb, 0.56f, 0.0f, 0.96f, 0.0f}; }
inline PbrMat fabric(V3 rgb) { return {rgb, 0.86f, 0.0f, 0.92f, 0.0f}; }
inline PbrMat steel() { return {{0.45f, 0.48f, 0.52f}, 0.34f, 0.85f, 0.95f, 0.0f}; }
inline PbrMat neonSign(V3 rgb) { return {rgb, 0.30f, 0.0f, 1.0f, 2.0f}; }
}  // namespace mat

// Simplified collision hull for mobile physics & raycasts.
struct CollisionBox {
  V3 center = {0, 0, 0};
  V3 halfExtents = {1, 1, 1};
};

// Indexed 3D triangle mesh.
struct MeshData {
  std::vector<VertexPBR> vertices;
  std::vector<uint32_t> indices;
  V3 boundsMin = {0, 0, 0};
  V3 boundsMax = {0, 0, 0};
  float boundRadius = 0.0f;

  void clear() {
    vertices.clear();
    indices.clear();
    boundsMin = boundsMax = {0, 0, 0};
    boundRadius = 0.0f;
  }

  bool empty() const { return vertices.empty() || indices.empty(); }
  uint32_t triangleCount() const { return static_cast<uint32_t>(indices.size() / 3); }

  void computeBounds();
  void appendTransformed(const MeshData& src, const M4& transform, const PbrMat* overrideMat = nullptr);
};

// 4-Level LOD container (LOD0: high detail -> LOD3: distant proxy).
enum MeshLODLevel { LOD0 = 0, LOD1 = 1, LOD2 = 2, LOD3 = 3, LOD_COUNT = 4 };

struct LODGroup {
  std::string name;
  MeshData lods[LOD_COUNT];
  CollisionBox collision;
  float lodDistances[3] = {45.0f, 120.0f, 260.0f};

  int selectLOD(float dist) const {
    if (dist < lodDistances[0]) return LOD0;
    if (dist < lodDistances[1]) return LOD1;
    if (dist < lodDistances[2]) return LOD2;
    return LOD3;
  }

  const MeshData& meshForDistance(float dist) const {
    int lvl = selectLOD(dist);
    while (lvl > 0 && lods[lvl].empty()) lvl--;
    return lods[lvl];
  }
};

// Procedural solid geometry builder with clean topology & UV unwrapping.
class MeshBuilder {
 public:
  explicit MeshBuilder(MeshData& target) : mesh_(target) {}

  void setMaterial(const PbrMat& m) { mat_ = m; }
  void setAO(float ao) { mat_.ao = ao; }

  // Adds a solid 3D box centered at `center` with full dimensions `size`.
  void addBox(V3 center, V3 size, const M4* xform = nullptr);

  // Adds a chamfered/beveled 3D box (clean edge loops for specular highlights).
  void addBeveledBox(V3 center, V3 size, float bevel, const M4* xform = nullptr);

  // Adds a 3D cylinder (optionally tapered: rBottom -> rTop) along +Y.
  void addCylinder(V3 baseCenter, float rBottom, float rTop, float height,
                   int segments, bool capBottom = true, bool capTop = true,
                   const M4* xform = nullptr);

  // Adds a 3D wheel/tire cylinder along X-axis (for vehicle wheels).
  void addWheel(V3 center, float radius, float width, int segments,
                float rimRatio = 0.58f, int spokes = 5);

  // Adds a UV-mapped 3D sphere / ellipsoid.
  void addEllipsoid(V3 center, V3 radii, int slices, int stacks, const M4* xform = nullptr);

  // Adds a lathe (surface of revolution around Y axis) for domes, stupas, pillars.
  // profile: pairs of (radius, y).
  void addLathe(V3 origin, const std::vector<std::pair<float, float>>& profile,
                int segments, const M4* xform = nullptr);

  // Adds a pitched gable roof over a rectangular footprint.
  void addGableRoof(V3 baseCenter, float widthX, float lengthZ, float ridgeHeight,
                    float overhang = 0.25f, const M4* xform = nullptr);

  // Adds a single quad (2 triangles) with explicit normal & UVs.
  void addQuad(V3 a, V3 b, V3 c, V3 d, V3 normal, float u0 = 0, float v0 = 0,
               float u1 = 1, float v1 = 1);

  // Adds a single triangle.
  void addTri(V3 a, V3 b, V3 c, V3 normal, float ua = 0, float va = 0,
              float ub = 1, float vb = 0, float uc = 0.5f, float vc = 1);

 private:
  uint32_t emitVert(V3 p, V3 n, float u, float v, float aoScale = 1.0f);

  MeshData& mesh_;
  PbrMat mat_;
};

// Generates procedural PBR detail maps (normal + roughness/metallic/AO) in memory.
struct PbrTextureMaps {
  int size = 256;
  std::vector<uint8_t> normalRGBA;   // Tangent-space normal map (RG = XY, B = Z, A = height)
  std::vector<uint8_t> surfaceRGBA;  // R = roughness mult, G = micro-AO, B = crack/grain, A = 255
};

PbrTextureMaps generateProceduralPbrMaps(int size = 256);

}  // namespace pp
