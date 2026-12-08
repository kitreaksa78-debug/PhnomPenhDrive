#include "mesh_system.h"

#include <algorithm>
#include <cmath>

namespace pp {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float hash2(int x, int y) {
  uint32_t n = static_cast<uint32_t>(x * 374761393 + y * 668265263);
  n = (n ^ (n >> 13)) * 1274126177u;
  return static_cast<float>((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
}

inline float smoothNoise(float x, float y, int period) {
  int ix = static_cast<int>(std::floor(x));
  int iy = static_cast<int>(std::floor(y));
  float fx = x - ix, fy = y - iy;
  float ux = fx * fx * (3.0f - 2.0f * fx);
  float uy = fy * fy * (3.0f - 2.0f * fy);
  auto wrap = [period](int v) {
    int m = v % period;
    return m < 0 ? m + period : m;
  };
  float a = hash2(wrap(ix), wrap(iy));
  float b = hash2(wrap(ix + 1), wrap(iy));
  float c = hash2(wrap(ix), wrap(iy + 1));
  float d = hash2(wrap(ix + 1), wrap(iy + 1));
  return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}
}  // namespace

void MeshData::computeBounds() {
  if (vertices.empty()) {
    boundsMin = boundsMax = {0, 0, 0};
    boundRadius = 0.0f;
    return;
  }
  boundsMin = boundsMax = v3(vertices[0].px, vertices[0].py, vertices[0].pz);
  for (const auto& v : vertices) {
    boundsMin.x = std::min(boundsMin.x, v.px);
    boundsMin.y = std::min(boundsMin.y, v.py);
    boundsMin.z = std::min(boundsMin.z, v.pz);
    boundsMax.x = std::max(boundsMax.x, v.px);
    boundsMax.y = std::max(boundsMax.y, v.py);
    boundsMax.z = std::max(boundsMax.z, v.pz);
  }
  V3 center = (boundsMin + boundsMax) * 0.5f;
  float maxR2 = 0.0f;
  for (const auto& v : vertices) {
    V3 d = v3(v.px, v.py, v.pz) - center;
    maxR2 = std::max(maxR2, dot(d, d));
  }
  boundRadius = std::sqrt(maxR2);
}

void MeshData::appendTransformed(const MeshData& src, const M4& transform,
                                 const PbrMat* overrideMat) {
  if (src.empty()) return;
  uint32_t baseIdx = static_cast<uint32_t>(vertices.size());
  vertices.reserve(vertices.size() + src.vertices.size());
  indices.reserve(indices.size() + src.indices.size());

  for (const auto& v : src.vertices) {
    V3 p = matTransformPoint(transform, v3(v.px, v.py, v.pz));
    V3 n = matTransformDir(transform, v3(v.nx, v.ny, v.nz));
    VertexPBR out = v;
    out.px = p.x; out.py = p.y; out.pz = p.z;
    out.nx = n.x; out.ny = n.y; out.nz = n.z;
    if (overrideMat) {
      out.r = overrideMat->albedo.x;
      out.g = overrideMat->albedo.y;
      out.b = overrideMat->albedo.z;
      out.rough = overrideMat->rough;
      out.metal = overrideMat->metal;
      out.ao = overrideMat->ao;
      out.emissive = overrideMat->emissive;
    }
    vertices.push_back(out);
  }
  for (uint32_t idx : src.indices) {
    indices.push_back(baseIdx + idx);
  }
}

uint32_t MeshBuilder::emitVert(V3 p, V3 n, float u, float v, float aoScale) {
  uint32_t idx = static_cast<uint32_t>(mesh_.vertices.size());
  VertexPBR vert{};
  vert.px = p.x; vert.py = p.y; vert.pz = p.z;
  vert.nx = n.x; vert.ny = n.y; vert.nz = n.z;
  vert.u = u; vert.v = v;
  vert.r = mat_.albedo.x;
  vert.g = mat_.albedo.y;
  vert.b = mat_.albedo.z;
  vert.rough = mat_.rough;
  vert.metal = mat_.metal;
  vert.ao = clampf(mat_.ao * aoScale, 0.05f, 1.0f);
  vert.emissive = mat_.emissive;
  mesh_.vertices.push_back(vert);
  return idx;
}

void MeshBuilder::addTri(V3 a, V3 b, V3 c, V3 normal,
                         float ua, float va, float ub, float vb, float uc, float vc) {
  V3 n = normalize(normal);
  uint32_t i0 = emitVert(a, n, ua, va);
  uint32_t i1 = emitVert(b, n, ub, vb);
  uint32_t i2 = emitVert(c, n, uc, vc);
  mesh_.indices.push_back(i0);
  mesh_.indices.push_back(i1);
  mesh_.indices.push_back(i2);
}

void MeshBuilder::addQuad(V3 a, V3 b, V3 c, V3 d, V3 normal,
                          float u0, float v0, float u1, float v1) {
  V3 n = normalize(normal);
  uint32_t i0 = emitVert(a, n, u0, v0);
  uint32_t i1 = emitVert(b, n, u1, v0);
  uint32_t i2 = emitVert(c, n, u1, v1);
  uint32_t i3 = emitVert(d, n, u0, v1);
  mesh_.indices.push_back(i0);
  mesh_.indices.push_back(i1);
  mesh_.indices.push_back(i2);
  mesh_.indices.push_back(i0);
  mesh_.indices.push_back(i2);
  mesh_.indices.push_back(i3);
}

void MeshBuilder::addBox(V3 center, V3 size, const M4* xform) {
  V3 h = size * 0.5f;
  auto tp = [&](V3 p) {
    V3 q = center + p;
    return xform ? matTransformPoint(*xform, q) : q;
  };
  auto tn = [&](V3 n) {
    return xform ? matTransformDir(*xform, n) : n;
  };

  // +Z front
  addQuad(tp({-h.x, -h.y, h.z}), tp({h.x, -h.y, h.z}),
          tp({h.x, h.y, h.z}), tp({-h.x, h.y, h.z}), tn({0, 0, 1}));
  // -Z back
  addQuad(tp({h.x, -h.y, -h.z}), tp({-h.x, -h.y, -h.z}),
          tp({-h.x, h.y, -h.z}), tp({h.x, h.y, -h.z}), tn({0, 0, -1}));
  // +X right
  addQuad(tp({h.x, -h.y, h.z}), tp({h.x, -h.y, -h.z}),
          tp({h.x, h.y, -h.z}), tp({h.x, h.y, h.z}), tn({1, 0, 0}));
  // -X left
  addQuad(tp({-h.x, -h.y, -h.z}), tp({-h.x, -h.y, h.z}),
          tp({-h.x, h.y, h.z}), tp({-h.x, h.y, -h.z}), tn({-1, 0, 0}));
  // +Y top
  addQuad(tp({-h.x, h.y, h.z}), tp({h.x, h.y, h.z}),
          tp({h.x, h.y, -h.z}), tp({-h.x, h.y, -h.z}), tn({0, 1, 0}));
  // -Y bottom
  addQuad(tp({-h.x, -h.y, -h.z}), tp({h.x, -h.y, -h.z}),
          tp({h.x, -h.y, h.z}), tp({-h.x, -h.y, h.z}), tn({0, -1, 0}));
}

void MeshBuilder::addBeveledBox(V3 center, V3 size, float bevel, const M4* xform) {
  float b = std::min({bevel, size.x * 0.22f, size.y * 0.22f, size.z * 0.22f});
  if (b <= 0.002f) {
    addBox(center, size, xform);
    return;
  }
  V3 h = size * 0.5f;
  V3 ih = v3(h.x - b, h.y - b, h.z - b);
  auto tp = [&](V3 p) {
    V3 q = center + p;
    return xform ? matTransformPoint(*xform, q) : q;
  };
  auto tn = [&](V3 n) {
    return xform ? matTransformDir(*xform, n) : n;
  };

  // 6 main inset faces
  addQuad(tp({-ih.x, -ih.y, h.z}), tp({ih.x, -ih.y, h.z}),
          tp({ih.x, ih.y, h.z}), tp({-ih.x, ih.y, h.z}), tn({0, 0, 1}));
  addQuad(tp({ih.x, -ih.y, -h.z}), tp({-ih.x, -ih.y, -h.z}),
          tp({-ih.x, ih.y, -h.z}), tp({ih.x, ih.y, -h.z}), tn({0, 0, -1}));
  addQuad(tp({h.x, -ih.y, ih.z}), tp({h.x, -ih.y, -ih.z}),
          tp({h.x, ih.y, -ih.z}), tp({h.x, ih.y, ih.z}), tn({1, 0, 0}));
  addQuad(tp({-h.x, -ih.y, -ih.z}), tp({-h.x, -ih.y, ih.z}),
          tp({-h.x, ih.y, ih.z}), tp({-h.x, ih.y, -ih.z}), tn({-1, 0, 0}));
  addQuad(tp({-ih.x, h.y, ih.z}), tp({ih.x, h.y, ih.z}),
          tp({ih.x, h.y, -ih.z}), tp({-ih.x, h.y, -ih.z}), tn({0, 1, 0}));
  addQuad(tp({-ih.x, -h.y, -ih.z}), tp({ih.x, -h.y, -ih.z}),
          tp({ih.x, -h.y, ih.z}), tp({-ih.x, -h.y, ih.z}), tn({0, -1, 0}));

  // 12 beveled edges (top 4, bottom 4, vertical 4)
  // Top edges
  addQuad(tp({-ih.x, ih.y, h.z}), tp({ih.x, ih.y, h.z}),
          tp({ih.x, h.y, ih.z}), tp({-ih.x, h.y, ih.z}), tn({0, 0.707f, 0.707f}));
  addQuad(tp({ih.x, ih.y, -h.z}), tp({-ih.x, ih.y, -h.z}),
          tp({-ih.x, h.y, -ih.z}), tp({ih.x, h.y, -ih.z}), tn({0, 0.707f, -0.707f}));
  addQuad(tp({h.x, ih.y, ih.z}), tp({h.x, ih.y, -ih.z}),
          tp({ih.x, h.y, -ih.z}), tp({ih.x, h.y, ih.z}), tn({0.707f, 0.707f, 0}));
  addQuad(tp({-h.x, ih.y, -ih.z}), tp({-h.x, ih.y, ih.z}),
          tp({-ih.x, h.y, ih.z}), tp({-ih.x, h.y, -ih.z}), tn({-0.707f, 0.707f, 0}));

  // Bottom edges
  addQuad(tp({-ih.x, -h.y, ih.z}), tp({ih.x, -h.y, ih.z}),
          tp({ih.x, -ih.y, h.z}), tp({-ih.x, -ih.y, h.z}), tn({0, -0.707f, 0.707f}));
  addQuad(tp({ih.x, -h.y, -h.z}), tp({-ih.x, -h.y, -h.z}),
          tp({-ih.x, -ih.y, -h.z}), tp({ih.x, -ih.y, -h.z}), tn({0, -0.707f, -0.707f}));
  addQuad(tp({ih.x, -h.y, ih.z}), tp({ih.x, -h.y, -ih.z}),
          tp({h.x, -ih.y, -ih.z}), tp({h.x, -ih.y, ih.z}), tn({0.707f, -0.707f, 0}));
  addQuad(tp({-ih.x, -h.y, -ih.z}), tp({-ih.x, -h.y, ih.z}),
          tp({-h.x, -ih.y, ih.z}), tp({-h.x, -ih.y, -ih.z}), tn({-0.707f, -0.707f, 0}));

  // Vertical edges
  addQuad(tp({ih.x, -ih.y, h.z}), tp({h.x, -ih.y, ih.z}),
          tp({h.x, ih.y, ih.z}), tp({ih.x, ih.y, h.z}), tn({0.707f, 0, 0.707f}));
  addQuad(tp({h.x, -ih.y, -ih.z}), tp({ih.x, -ih.y, -h.z}),
          tp({ih.x, ih.y, -h.z}), tp({h.x, ih.y, -ih.z}), tn({0.707f, 0, -0.707f}));
  addQuad(tp({-h.x, -ih.y, ih.z}), tp({-ih.x, -ih.y, h.z}),
          tp({-ih.x, ih.y, h.z}), tp({-h.x, ih.y, ih.z}), tn({-0.707f, 0, 0.707f}));
  addQuad(tp({-ih.x, -ih.y, -h.z}), tp({-h.x, -ih.y, -ih.z}),
          tp({-h.x, ih.y, -ih.z}), tp({-ih.x, ih.y, -ih.z}), tn({-0.707f, 0, -0.707f}));

  // 8 corner bevel triangles
  for (int sx : {-1, 1}) {
    for (int sy : {-1, 1}) {
      for (int sz : {-1, 1}) {
        V3 vx = v3(sx * h.x, sy * ih.y, sz * ih.z);
        V3 vy = v3(sx * ih.x, sy * h.y, sz * ih.z);
        V3 vz = v3(sx * ih.x, sy * ih.y, sz * h.z);
        V3 cn = normalize(v3(static_cast<float>(sx), static_cast<float>(sy), static_cast<float>(sz)));
        if (sx * sy * sz > 0) {
          addTri(tp(vx), tp(vy), tp(vz), tn(cn));
        } else {
          addTri(tp(vx), tp(vz), tp(vy), tn(cn));
        }
      }
    }
  }
}

void MeshBuilder::addCylinder(V3 baseCenter, float rBottom, float rTop, float height,
                              int segments, bool capBottom, bool capTop, const M4* xform) {
  if (segments < 3) segments = 3;
  auto tp = [&](V3 p) { return xform ? matTransformPoint(*xform, p) : p; };
  auto tn = [&](V3 n) { return xform ? matTransformDir(*xform, n) : n; };

  float dr = rBottom - rTop;
  float slopeLen = std::sqrt(dr * dr + height * height);
  float ny = slopeLen > 1e-5f ? dr / slopeLen : 0.0f;
  float nr = slopeLen > 1e-5f ? height / slopeLen : 1.0f;

  uint32_t baseV = static_cast<uint32_t>(mesh_.vertices.size());
  for (int i = 0; i <= segments; i++) {
    float u = static_cast<float>(i) / segments;
    float a = u * kTwoPi;
    float ca = std::cos(a), sa = std::sin(a);
    V3 n = tn(v3(ca * nr, ny, sa * nr));
    V3 pb = tp(baseCenter + v3(ca * rBottom, 0.0f, sa * rBottom));
    V3 pt = tp(baseCenter + v3(ca * rTop, height, sa * rTop));
    emitVert(pb, n, u, 0.0f);
    emitVert(pt, n, u, 1.0f);
  }
  for (int i = 0; i < segments; i++) {
    uint32_t b0 = baseV + i * 2;
    uint32_t t0 = b0 + 1;
    uint32_t b1 = b0 + 2;
    uint32_t t1 = b0 + 3;
    mesh_.indices.push_back(b0);
    mesh_.indices.push_back(t0);
    mesh_.indices.push_back(t1);
    mesh_.indices.push_back(b0);
    mesh_.indices.push_back(t1);
    mesh_.indices.push_back(b1);
  }

  if (capTop && rTop > 0.001f) {
    V3 tc = tp(baseCenter + v3(0, height, 0));
    V3 tnTop = tn(v3(0, 1, 0));
    uint32_t cIdx = emitVert(tc, tnTop, 0.5f, 0.5f);
    for (int i = 0; i < segments; i++) {
      float a0 = (static_cast<float>(i) / segments) * kTwoPi;
      float a1 = (static_cast<float>(i + 1) / segments) * kTwoPi;
      V3 p0 = tp(baseCenter + v3(std::cos(a0) * rTop, height, std::sin(a0) * rTop));
      V3 p1 = tp(baseCenter + v3(std::cos(a1) * rTop, height, std::sin(a1) * rTop));
      uint32_t v0 = emitVert(p0, tnTop, 0.5f + 0.5f * std::cos(a0), 0.5f + 0.5f * std::sin(a0));
      uint32_t v1 = emitVert(p1, tnTop, 0.5f + 0.5f * std::cos(a1), 0.5f + 0.5f * std::sin(a1));
      mesh_.indices.push_back(cIdx);
      mesh_.indices.push_back(v1);
      mesh_.indices.push_back(v0);
    }
  }

  if (capBottom && rBottom > 0.001f) {
    V3 bc = tp(baseCenter);
    V3 bn = tn(v3(0, -1, 0));
    uint32_t cIdx = emitVert(bc, bn, 0.5f, 0.5f);
    for (int i = 0; i < segments; i++) {
      float a0 = (static_cast<float>(i) / segments) * kTwoPi;
      float a1 = (static_cast<float>(i + 1) / segments) * kTwoPi;
      V3 p0 = tp(baseCenter + v3(std::cos(a0) * rBottom, 0.0f, std::sin(a0) * rBottom));
      V3 p1 = tp(baseCenter + v3(std::cos(a1) * rBottom, 0.0f, std::sin(a1) * rBottom));
      uint32_t v0 = emitVert(p0, bn, 0.5f + 0.5f * std::cos(a0), 0.5f + 0.5f * std::sin(a0));
      uint32_t v1 = emitVert(p1, bn, 0.5f + 0.5f * std::cos(a1), 0.5f + 0.5f * std::sin(a1));
      mesh_.indices.push_back(cIdx);
      mesh_.indices.push_back(v0);
      mesh_.indices.push_back(v1);
    }
  }
}

void MeshBuilder::addWheel(V3 center, float radius, float width, int segments,
                           float rimRatio, int spokes) {
  if (segments < 8) segments = 8;
  float hw = width * 0.5f;
  float hwTread = hw * 0.82f;
  float rShoulder = radius * 0.94f;
  float rRim = radius * rimRatio;
  float rHub = radius * 0.20f;
  float rDisc = rRim * 0.72f;

  // Tire tread, rounded shoulder bevels, and sidewalls (aligned along X axis).
  setMaterial(mat::tireRubber());
  for (int i = 0; i < segments; i++) {
    float a0 = (static_cast<float>(i) / segments) * kTwoPi;
    float a1 = (static_cast<float>(i + 1) / segments) * kTwoPi;
    float c0 = std::cos(a0), s0 = std::sin(a0);
    float c1 = std::cos(a1), s1 = std::sin(a1);
    float am = (a0 + a1) * 0.5f;
    V3 nRad = normalize(v3(0.0f, std::sin(am), std::cos(am)));

    // Center tread band
    V3 t00 = center + v3(-hwTread, s0 * radius, c0 * radius);
    V3 t01 = center + v3(hwTread, s0 * radius, c0 * radius);
    V3 t11 = center + v3(hwTread, s1 * radius, c1 * radius);
    V3 t10 = center + v3(-hwTread, s1 * radius, c1 * radius);
    addQuad(t00, t01, t11, t10, nRad, 0, static_cast<float>(i) / segments, 1,
            static_cast<float>(i + 1) / segments);

    // Outer & inner shoulder bevels for rounded tire profile
    V3 s0L = center + v3(-hw, s0 * rShoulder, c0 * rShoulder);
    V3 s1L = center + v3(-hw, s1 * rShoulder, c1 * rShoulder);
    V3 nShL = normalize(v3(-0.6f, nRad.y * 0.8f, nRad.z * 0.8f));
    addQuad(s0L, t00, t10, s1L, nShL);

    V3 s0R = center + v3(hw, s0 * rShoulder, c0 * rShoulder);
    V3 s1R = center + v3(hw, s1 * rShoulder, c1 * rShoulder);
    V3 nShR = normalize(v3(0.6f, nRad.y * 0.8f, nRad.z * 0.8f));
    addQuad(t01, s0R, s1R, t11, nShR);

    // Tire sidewalls
    V3 r0L = center + v3(-hw * 0.94f, s0 * rRim, c0 * rRim);
    V3 r1L = center + v3(-hw * 0.94f, s1 * rRim, c1 * rRim);
    addQuad(r0L, s0L, s1L, r1L, v3(-1, 0, 0));

    V3 r0R = center + v3(hw * 0.94f, s0 * rRim, c0 * rRim);
    V3 r1R = center + v3(hw * 0.94f, s1 * rRim, c1 * rRim);
    addQuad(s0R, r0R, r1R, s1R, v3(1, 0, 0));
  }

  // Metallic alloy outer lip & inner recessed barrel
  setMaterial(mat::alloyRim());
  for (int i = 0; i < segments; i++) {
    float a0 = (static_cast<float>(i) / segments) * kTwoPi;
    float a1 = (static_cast<float>(i + 1) / segments) * kTwoPi;
    float c0 = std::cos(a0), s0 = std::sin(a0);
    float c1 = std::cos(a1), s1 = std::sin(a1);
    V3 nIn = normalize(v3(0.0f, -std::sin((a0 + a1) * 0.5f), -std::cos((a0 + a1) * 0.5f)));

    // Outer rim lip
    V3 r0L = center + v3(-hw * 0.94f, s0 * rRim, c0 * rRim);
    V3 r1L = center + v3(-hw * 0.94f, s1 * rRim, c1 * rRim);
    V3 d0L = center + v3(-hw * 0.56f, s0 * rRim * 0.92f, c0 * rRim * 0.92f);
    V3 d1L = center + v3(-hw * 0.56f, s1 * rRim * 0.92f, c1 * rRim * 0.92f);
    addQuad(d0L, r0L, r1L, d1L, nIn);

    V3 r0R = center + v3(hw * 0.94f, s0 * rRim, c0 * rRim);
    V3 r1R = center + v3(hw * 0.94f, s1 * rRim, c1 * rRim);
    V3 d0R = center + v3(hw * 0.56f, s0 * rRim * 0.92f, c0 * rRim * 0.92f);
    V3 d1R = center + v3(hw * 0.56f, s1 * rRim * 0.92f, c1 * rRim * 0.92f);
    addQuad(r0R, d0R, d1R, r1R, nIn);
  }

  // Brake disc rotor inside wheel
  if (spokes > 0) {
    setMaterial(mat::steel());
    M4 discRot = matMul(matTranslate(center - v3(hw * 0.20f, 0, 0)), matRotZ(-1.5707963f));
    addCylinder(v3(0, 0, 0), rDisc, rDisc, hw * 0.40f,
                segments > 12 ? 12 : 8, true, true, &discRot);
    // Center alloy hub cap
    setMaterial(mat::alloyRim());
    M4 hubRot = matMul(matTranslate(center - v3(hw * 0.72f, 0, 0)), matRotZ(-1.5707963f));
    addCylinder(v3(0, 0, 0), rHub, rHub * 0.85f, hw * 1.44f, 10, true, true, &hubRot);
  }

  // Sculpted 3D alloy spokes (split-spoke look on high LOD)
  setMaterial(mat::alloyRim());
  for (int s = 0; s < spokes; s++) {
    float ang = (static_cast<float>(s) / spokes) * kTwoPi;
    M4 rot = matMul(matTranslate(center), matRotX(ang));
    addBox(v3(0, (rRim * 0.92f + rHub) * 0.5f, 0),
           v3(width * 0.78f, rRim * 0.92f - rHub, rRim * 0.14f), &rot);
  }
}

void MeshBuilder::addEllipsoid(V3 center, V3 radii, int slices, int stacks, const M4* xform) {
  if (slices < 4) slices = 4;
  if (stacks < 3) stacks = 3;
  auto tp = [&](V3 p) { return xform ? matTransformPoint(*xform, p) : p; };
  auto tn = [&](V3 n) { return xform ? matTransformDir(*xform, n) : n; };

  uint32_t baseV = static_cast<uint32_t>(mesh_.vertices.size());
  for (int st = 0; st <= stacks; st++) {
    float v = static_cast<float>(st) / stacks;
    float phi = v * kPi;
    float sp = std::sin(phi), cp = std::cos(phi);
    for (int sl = 0; sl <= slices; sl++) {
      float u = static_cast<float>(sl) / slices;
      float theta = u * kTwoPi;
      float st_ = std::sin(theta), ct = std::cos(theta);
      V3 dir = v3(sp * ct, cp, sp * st_);
      V3 pos = tp(center + v3(dir.x * radii.x, dir.y * radii.y, dir.z * radii.z));
      V3 nrm = tn(normalize(v3(dir.x / std::max(radii.x, 1e-4f),
                               dir.y / std::max(radii.y, 1e-4f),
                               dir.z / std::max(radii.z, 1e-4f))));
      emitVert(pos, nrm, u, v);
    }
  }
  int stride = slices + 1;
  for (int st = 0; st < stacks; st++) {
    for (int sl = 0; sl < slices; sl++) {
      uint32_t a = baseV + st * stride + sl;
      uint32_t b = a + 1;
      uint32_t c = a + stride;
      uint32_t d = c + 1;
      mesh_.indices.push_back(a);
      mesh_.indices.push_back(c);
      mesh_.indices.push_back(b);
      mesh_.indices.push_back(b);
      mesh_.indices.push_back(c);
      mesh_.indices.push_back(d);
    }
  }
}

void MeshBuilder::addLathe(V3 origin, const std::vector<std::pair<float, float>>& profile,
                           int segments, const M4* xform) {
  if (profile.size() < 2 || segments < 3) return;
  auto tp = [&](V3 p) { return xform ? matTransformPoint(*xform, p) : p; };
  auto tn = [&](V3 n) { return xform ? matTransformDir(*xform, n) : n; };

  uint32_t baseV = static_cast<uint32_t>(mesh_.vertices.size());
  size_t rows = profile.size();
  for (size_t r = 0; r < rows; r++) {
    float rad = profile[r].first;
    float y = profile[r].second;
    float dr = 0.0f, dy = 1.0f;
    if (r + 1 < rows) {
      dr = profile[r + 1].first - rad;
      dy = profile[r + 1].second - y;
    } else if (r > 0) {
      dr = rad - profile[r - 1].first;
      dy = y - profile[r - 1].second;
    }
    float len = std::sqrt(dr * dr + dy * dy);
    float nr = len > 1e-5f ? dy / len : 1.0f;
    float ny = len > 1e-5f ? -dr / len : 0.0f;
    float vCoord = static_cast<float>(r) / static_cast<float>(rows - 1);

    for (int s = 0; s <= segments; s++) {
      float uCoord = static_cast<float>(s) / segments;
      float a = uCoord * kTwoPi;
      float ca = std::cos(a), sa = std::sin(a);
      V3 pos = tp(origin + v3(ca * rad, y, sa * rad));
      V3 nrm = tn(v3(ca * nr, ny, sa * nr));
      emitVert(pos, nrm, uCoord, vCoord);
    }
  }
  int stride = segments + 1;
  for (size_t r = 0; r + 1 < rows; r++) {
    for (int s = 0; s < segments; s++) {
      uint32_t a = baseV + static_cast<uint32_t>(r) * stride + s;
      uint32_t b = a + 1;
      uint32_t c = a + stride;
      uint32_t d = c + 1;
      mesh_.indices.push_back(a);
      mesh_.indices.push_back(c);
      mesh_.indices.push_back(b);
      mesh_.indices.push_back(b);
      mesh_.indices.push_back(c);
      mesh_.indices.push_back(d);
    }
  }
}

void MeshBuilder::addGableRoof(V3 baseCenter, float widthX, float lengthZ,
                               float ridgeHeight, float overhang, const M4* xform) {
  float hx = widthX * 0.5f + overhang;
  float hz = lengthZ * 0.5f + overhang;
  auto tp = [&](V3 p) {
    V3 q = baseCenter + p;
    return xform ? matTransformPoint(*xform, q) : q;
  };
  auto tn = [&](V3 n) { return xform ? matTransformDir(*xform, n) : n; };

  V3 nLeft = tn(normalize(v3(-ridgeHeight, hx, 0)));
  V3 nRight = tn(normalize(v3(ridgeHeight, hx, 0)));

  // Left slope
  addQuad(tp({-hx, 0, -hz}), tp({-hx, 0, hz}),
          tp({0, ridgeHeight, hz}), tp({0, ridgeHeight, -hz}), nLeft);
  // Right slope
  addQuad(tp({hx, 0, hz}), tp({hx, 0, -hz}),
          tp({0, ridgeHeight, -hz}), tp({0, ridgeHeight, hz}), nRight);
  // Front & back gable triangles
  addTri(tp({-hx, 0, hz}), tp({hx, 0, hz}), tp({0, ridgeHeight, hz}), tn({0, 0, 1}));
  addTri(tp({hx, 0, -hz}), tp({-hx, 0, -hz}), tp({0, ridgeHeight, -hz}), tn({0, 0, -1}));
}

PbrTextureMaps generateProceduralPbrMaps(int size) {
  PbrTextureMaps maps;
  maps.size = size;
  maps.normalRGBA.resize(static_cast<size_t>(size) * size * 4);
  maps.surfaceRGBA.resize(static_cast<size_t>(size) * size * 4);

  std::vector<float> height(static_cast<size_t>(size) * size);
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      float fx = static_cast<float>(x) / size;
      float fy = static_cast<float>(y) / size;
      float n1 = smoothNoise(fx * 8.0f, fy * 8.0f, 8);
      float n2 = smoothNoise(fx * 24.0f, fy * 24.0f, 24);
      float n3 = smoothNoise(fx * 64.0f, fy * 64.0f, 64);
      // Subtle surface micro-cracks & stone/asphalt grain
      float ridge = 1.0f - std::fabs(n2 * 2.0f - 1.0f);
      float crack = ridge > 0.93f ? (ridge - 0.93f) * 8.0f : 0.0f;
      float h = clampf(0.5f * n1 + 0.3f * n2 + 0.2f * n3 - 0.25f * crack, 0.0f, 1.0f);
      height[static_cast<size_t>(y) * size + x] = h;

      uint8_t roughU = static_cast<uint8_t>(clampf(0.78f + 0.35f * (1.0f - h), 0.2f, 1.0f) * 255.0f);
      uint8_t aoU = static_cast<uint8_t>(clampf(0.75f + 0.25f * h - 0.35f * crack, 0.2f, 1.0f) * 255.0f);
      uint8_t crackU = static_cast<uint8_t>(clampf(crack, 0.0f, 1.0f) * 255.0f);
      size_t idx = (static_cast<size_t>(y) * size + x) * 4;
      maps.surfaceRGBA[idx + 0] = roughU;
      maps.surfaceRGBA[idx + 1] = aoU;
      maps.surfaceRGBA[idx + 2] = crackU;
      maps.surfaceRGBA[idx + 3] = 255;
    }
  }

  const float strength = 2.4f;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      int xm = (x - 1 + size) % size;
      int xp = (x + 1) % size;
      int ym = (y - 1 + size) % size;
      int yp = (y + 1) % size;
      float dx = (height[y * size + xp] - height[y * size + xm]) * strength;
      float dy = (height[yp * size + x] - height[ym * size + x]) * strength;
      V3 n = normalize(v3(-dx, -dy, 1.0f));
      size_t idx = (static_cast<size_t>(y) * size + x) * 4;
      maps.normalRGBA[idx + 0] = static_cast<uint8_t>((n.x * 0.5f + 0.5f) * 255.0f);
      maps.normalRGBA[idx + 1] = static_cast<uint8_t>((n.y * 0.5f + 0.5f) * 255.0f);
      maps.normalRGBA[idx + 2] = static_cast<uint8_t>((n.z * 0.5f + 0.5f) * 255.0f);
      maps.normalRGBA[idx + 3] = static_cast<uint8_t>(height[y * size + x] * 255.0f);
    }
  }
  return maps;
}

}  // namespace pp
