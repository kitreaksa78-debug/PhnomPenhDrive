// Small math library for the Phnom Penh Drive engine.
// Right-handed, Y up, +X east, +Z south. Angles in radians.
#pragma once

#include <cmath>

namespace pp {

struct V3 {
  float x = 0, y = 0, z = 0;
};

inline V3 v3(float x, float y, float z) { return V3{x, y, z}; }
inline V3 operator+(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
inline V3& operator+=(V3& a, V3 b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) {
  return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline V3 normalize(V3 a) {
  float l = std::sqrt(dot(a, a));
  return l > 1e-6f ? a * (1.0f / l) : a;
}

inline float clampf(float v, float lo, float hi) {
  if (!(v >= lo)) return lo;
  if (v > hi) return hi;
  return v;
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float approach(float cur, float target, float rate) {
  return cur + (target - cur) * clampf(rate, 0.0f, 1.0f);
}
// Shortest signed difference between two angles.
inline float angleDelta(float from, float to) {
  float d = std::fmod(to - from + 3.14159265f, 6.2831853f);
  if (d < 0) d += 6.2831853f;
  return d - 3.14159265f;
}

// Column-major 4x4, GL convention.
struct M4 {
  float m[16];
};

inline M4 matIdentity() {
  M4 r{};
  r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
  return r;
}
inline M4 matMul(const M4& a, const M4& b) {
  M4 r{};
  for (int c = 0; c < 4; c++)
    for (int row = 0; row < 4; row++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += a.m[k * 4 + row] * b.m[c * 4 + k];
      r.m[c * 4 + row] = s;
    }
  return r;
}
inline M4 matTranslate(V3 t) {
  M4 r = matIdentity();
  r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
  return r;
}
inline M4 matScale(V3 s) {
  M4 r = matIdentity();
  r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z;
  return r;
}
inline M4 matRotY(float a) {
  M4 r = matIdentity();
  float c = std::cos(a), s = std::sin(a);
  r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
  return r;
}
inline M4 matPerspective(float fovy, float aspect, float zn, float zf) {
  M4 r{};
  float f = 1.0f / std::tan(fovy * 0.5f);
  r.m[0] = f / aspect;
  r.m[5] = f;
  r.m[10] = (zf + zn) / (zn - zf);
  r.m[11] = -1.0f;
  r.m[14] = (2.0f * zf * zn) / (zn - zf);
  return r;
}
inline M4 matOrtho(float l, float r, float b, float t, float zn, float zf) {
  M4 o{};
  o.m[0] = 2.0f / (r - l);
  o.m[5] = 2.0f / (t - b);
  o.m[10] = -2.0f / (zf - zn);
  o.m[12] = -(r + l) / (r - l);
  o.m[13] = -(t + b) / (t - b);
  o.m[14] = -(zf + zn) / (zf - zn);
  o.m[15] = 1.0f;
  return o;
}
inline M4 matLookAt(V3 eye, V3 at, V3 up) {
  V3 f = normalize(at - eye);
  V3 s = normalize(cross(f, up));
  V3 u = cross(s, f);
  M4 r = matIdentity();
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
  r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -dot(s, eye);
  r.m[13] = -dot(u, eye);
  r.m[14] = dot(f, eye);
  return r;
}

}  // namespace pp
