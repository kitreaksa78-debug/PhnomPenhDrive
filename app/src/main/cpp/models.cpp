// Procedural meshes for the 100 vehicle variants, the 100 pedestrian variants
// and the airliners. Everything is generated from code at start-up, so the APK
// stays small and every variant is a real 3D model with PBR materials.

#include "models.h"

#include <cmath>
#include <cstring>

namespace pp {
namespace {

const float kZero[3] = {0.0f, 0.0f, 0.0f};

// ------------------------------------------------------------- builder ----
struct MB {
  std::vector<float>* v;

  void add(float x, float y, float z, float nx, float ny, float nz, float u,
           float w, float mat, float bone, const float* piv) {
    v->push_back(x);
    v->push_back(y);
    v->push_back(z);
    v->push_back(nx);
    v->push_back(ny);
    v->push_back(nz);
    v->push_back(u);
    v->push_back(w);
    v->push_back(mat);
    v->push_back(bone);
    v->push_back(piv[0]);
    v->push_back(piv[1]);
    v->push_back(piv[2]);
  }

  static void faceUv(const float* p, float nx, float ny, float nz, float* u, float* w) {
    if (std::fabs(ny) > 0.7f) {
      *u = p[0] * 0.5f;
      *w = p[2] * 0.5f;
    } else if (std::fabs(nx) > std::fabs(nz)) {
      *u = p[2] * 0.5f;
      *w = p[1] * 0.5f;
    } else {
      *u = p[0] * 0.5f;
      *w = p[1] * 0.5f;
    }
  }

  void tri(const float* a, const float* b, const float* c, float nx, float ny, float nz,
           float mat, float bone, const float* piv) {
    float u0, w0, u1, w1, u2, w2;
    faceUv(a, nx, ny, nz, &u0, &w0);
    faceUv(b, nx, ny, nz, &u1, &w1);
    faceUv(c, nx, ny, nz, &u2, &w2);
    add(a[0], a[1], a[2], nx, ny, nz, u0, w0, mat, bone, piv);
    add(b[0], b[1], b[2], nx, ny, nz, u1, w1, mat, bone, piv);
    add(c[0], c[1], c[2], nx, ny, nz, u2, w2, mat, bone, piv);
  }

  void quad(const float* a, const float* b, const float* c, const float* d, float nx,
            float ny, float nz, float mat, float bone, const float* piv) {
    tri(a, b, c, nx, ny, nz, mat, bone, piv);
    tri(a, c, d, nx, ny, nz, mat, bone, piv);
  }

  void box(float cx, float cy, float cz, float hx, float hy, float hz, float mat,
           float bone = BONE_STATIC, const float* piv = kZero) {
    const float x0 = cx - hx, x1 = cx + hx;
    const float y0 = cy - hy, y1 = cy + hy;
    const float z0 = cz - hz, z1 = cz + hz;
    const float p0[3] = {x0, y0, z0}, p1[3] = {x1, y0, z0};
    const float p2[3] = {x1, y1, z0}, p3[3] = {x0, y1, z0};
    const float p4[3] = {x0, y0, z1}, p5[3] = {x1, y0, z1};
    const float p6[3] = {x1, y1, z1}, p7[3] = {x0, y1, z1};
    quad(p4, p5, p6, p7, 0, 0, 1, mat, bone, piv);    // front +Z
    quad(p1, p0, p3, p2, 0, 0, -1, mat, bone, piv);   // back -Z
    quad(p5, p1, p2, p6, 1, 0, 0, mat, bone, piv);    // right +X
    quad(p0, p4, p7, p3, -1, 0, 0, mat, bone, piv);   // left -X
    quad(p7, p6, p2, p3, 0, 1, 0, mat, bone, piv);    // top
    quad(p0, p1, p5, p4, 0, -1, 0, mat, bone, piv);   // bottom
  }

  // Wheel: tread around the X axis, chrome hub on the outer face.
  void wheel(float cx, float cy, float cz, float r, float halfW, float outerSign) {
    const int sides = 12;
    const float piv[3] = {cx, cy, cz};
    for (int i = 0; i < sides; i++) {
      const float a0 = 6.2831853f * i / sides;
      const float a1 = 6.2831853f * (i + 1) / sides;
      const float y0 = cy + std::cos(a0) * r, z0 = cz + std::sin(a0) * r;
      const float y1 = cy + std::cos(a1) * r, z1 = cz + std::sin(a1) * r;
      const float m0[3] = {cx - halfW, y0, z0}, n0[3] = {cx + halfW, y0, z0};
      const float m1[3] = {cx - halfW, y1, z1}, n1[3] = {cx + halfW, y1, z1};
      const float na = (a0 + a1) * 0.5f;
      const float nx = 0, ny = std::cos(na), nz = std::sin(na);
      const float u0 = a0 * r, u1 = a1 * r;
      add(m0[0], m0[1], m0[2], nx, ny, nz, u0, 0.0f, MAT_RUBBER, BONE_WHEEL, piv);
      add(n0[0], n0[1], n0[2], nx, ny, nz, u0, 1.0f, MAT_RUBBER, BONE_WHEEL, piv);
      add(n1[0], n1[1], n1[2], nx, ny, nz, u1, 1.0f, MAT_RUBBER, BONE_WHEEL, piv);
      add(m0[0], m0[1], m0[2], nx, ny, nz, u0, 0.0f, MAT_RUBBER, BONE_WHEEL, piv);
      add(n1[0], n1[1], n1[2], nx, ny, nz, u1, 1.0f, MAT_RUBBER, BONE_WHEEL, piv);
      add(m1[0], m1[1], m1[2], nx, ny, nz, u1, 0.0f, MAT_RUBBER, BONE_WHEEL, piv);
    }
    // Hub discs: chrome on the visible side, dark inside.
    for (int s = 0; s < 2; s++) {
      const float x = cx + (s == 0 ? halfW : -halfW) * outerSign;
      const float nx = (s == 0 ? 1.0f : -1.0f) * outerSign;
      const float mat = s == 0 ? MAT_CHROME : MAT_RUBBER;
      const float hubR = r * 0.42f;
      for (int i = 0; i < sides; i++) {
        const float a0 = 6.2831853f * i / sides;
        const float a1 = 6.2831853f * (i + 1) / sides;
        const float c0[3] = {x, cy, cz};
        const float c1[3] = {x, cy + std::cos(a0) * hubR, cz + std::sin(a0) * hubR};
        const float c2[3] = {x, cy + std::cos(a1) * hubR, cz + std::sin(a1) * hubR};
        tri(c0, c1, c2, nx, 0, 0, mat, BONE_WHEEL, piv);
      }
    }
  }

  // Tapered tube along Y with rounded caps: arms, legs, necks and heads.
  // Carries a bone and a pivot so the limbs still swing when walking.
  void tubeY(float cx, float y0, float y1, float cz, float r0, float r1, int sides,
             float mat, float bone = BONE_STATIC, const float* piv = kZero) {
    for (int i = 0; i < sides; i++) {
      const float a0 = 6.2831853f * i / sides;
      const float a1 = 6.2831853f * (i + 1) / sides;
      const float c0 = std::cos(a0), s0 = std::sin(a0);
      const float c1 = std::cos(a1), s1 = std::sin(a1);
      const float na = (a0 + a1) * 0.5f;
      const float nx = std::cos(na), nz = std::sin(na);
      const float p0[3] = {cx + c0 * r0, y0, cz + s0 * r0};
      const float p1[3] = {cx + c1 * r0, y0, cz + s1 * r0};
      const float p2[3] = {cx + c1 * r1, y1, cz + s1 * r1};
      const float p3[3] = {cx + c0 * r1, y1, cz + s0 * r1};
      quad(p0, p1, p2, p3, nx, 0, nz, mat, bone, piv);
      const float b0[3] = {cx, y0, cz};
      const float t0[3] = {cx, y1, cz};
      tri(b0, p1, p0, 0, -1, 0, mat, bone, piv);
      tri(t0, p3, p2, 0, 1, 0, mat, bone, piv);
    }
  }

  // Tapered tube along Z (fuselage, engine nacelles).
  void tubeZ(float cx, float cy, float z0, float z1, float r0, float r1, int sides,
             float mat) {
    for (int i = 0; i < sides; i++) {
      const float a0 = 6.2831853f * i / sides;
      const float a1 = 6.2831853f * (i + 1) / sides;
      const float c0 = std::cos(a0), s0 = std::sin(a0);
      const float c1 = std::cos(a1), s1 = std::sin(a1);
      const float na = (a0 + a1) * 0.5f;
      const float nx = std::cos(na), ny = std::sin(na);
      const float p0[3] = {cx + c0 * r0, cy + s0 * r0, z0};
      const float p1[3] = {cx + c1 * r0, cy + s1 * r0, z0};
      const float p2[3] = {cx + c1 * r1, cy + s1 * r1, z1};
      const float p3[3] = {cx + c0 * r1, cy + s0 * r1, z1};
      quad(p0, p1, p2, p3, nx, ny, 0, mat, BONE_STATIC, kZero);
      const float c0c[3] = {cx, cy, z0};
      const float c1c[3] = {cx, cy, z1};
      tri(c0c, p1, p0, 0, 0, -1, mat, BONE_STATIC, kZero);
      tri(c1c, p3, p2, 0, 0, 1, mat, BONE_STATIC, kZero);
    }
  }
};

// ---------------------------------------------------------------- tables ---
struct KindPlan {
  VehicleKind kind;
  int count;
};
const KindPlan kPlan[] = {
    {VK_SEDAN, 18},  {VK_SUV, 16},      {VK_PICKUP, 10},   {VK_VAN, 9},
    {VK_MINIBUS, 8}, {VK_TRUCK, 7},     {VK_BUS, 6},       {VK_TUKTUK, 8},
    {VK_SCOOTER, 7}, {VK_UNDERBONE, 6}, {VK_SPORT, 3},     {VK_TOURING, 2},
};

VehicleSpec gSpec[kVehicleVariants];
PedSpec gPed[kPedVariants];
uint8_t gKind[kVehicleVariants];
int gFirst[VK_KIND_COUNT];
int gCount[VK_KIND_COUNT];
bool gReady = false;

uint32_t mix(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

float unit(uint32_t seed, int salt) {
  return (mix(seed + static_cast<uint32_t>(salt) * 0x9E3779B9u) >> 8) / 16777215.0f;
}

void ensureTables() {
  if (gReady) return;
  gReady = true;
  int idx = 0;
  for (const KindPlan& p : kPlan) {
    gFirst[p.kind] = idx;
    gCount[p.kind] = p.count;
    for (int k = 0; k < p.count; k++) gKind[idx + k] = static_cast<uint8_t>(p.kind);
    idx += p.count;
  }
  for (int i = 0; i < kVehicleVariants; i++) {
    const uint32_t s = static_cast<uint32_t>(i) * 2654435761u + 0x1234567u;
    const float j0 = unit(s, 0), j1 = unit(s, 1), j2 = unit(s, 2);
    VehicleSpec sp;
    sp.kind = static_cast<VehicleKind>(gKind[i]);
    switch (sp.kind) {
      case VK_SEDAN:
        sp.length = 4.45f + 0.60f * j0;
        sp.width = 1.72f + 0.16f * j1;
        sp.height = 1.40f + 0.12f * j2;
        sp.wheelR = 0.30f + 0.03f * j1;
        break;
      case VK_SUV:
        sp.length = 4.65f + 0.55f * j0;
        sp.width = 1.85f + 0.16f * j1;
        sp.height = 1.74f + 0.20f * j2;
        sp.wheelR = 0.36f + 0.04f * j1;
        break;
      case VK_PICKUP:
        sp.length = 5.10f + 0.65f * j0;
        sp.width = 1.85f + 0.20f * j1;
        sp.height = 1.74f + 0.22f * j2;
        sp.wheelR = 0.36f + 0.05f * j1;
        break;
      case VK_VAN:
        sp.length = 4.85f + 0.60f * j0;
        sp.width = 1.88f + 0.16f * j1;
        sp.height = 2.00f + 0.22f * j2;
        sp.wheelR = 0.33f + 0.03f * j1;
        break;
      case VK_MINIBUS:
        sp.length = 5.10f + 0.70f * j0;
        sp.width = 1.90f + 0.16f * j1;
        sp.height = 2.24f + 0.28f * j2;
        sp.wheelR = 0.35f + 0.04f * j1;
        break;
      case VK_TRUCK:
        sp.length = 6.40f + 1.60f * j0;
        sp.width = 2.20f + 0.28f * j1;
        sp.height = 2.85f + 0.45f * j2;
        sp.wheelR = 0.46f + 0.06f * j1;
        break;
      case VK_BUS:
        sp.length = 9.40f + 2.60f * j0;
        sp.width = 2.45f + 0.12f * j1;
        sp.height = 3.00f + 0.25f * j2;
        sp.wheelR = 0.48f + 0.04f * j1;
        break;
      case VK_TUKTUK:
        sp.length = 2.65f + 0.40f * j0;
        sp.width = 1.30f + 0.16f * j1;
        sp.height = 1.72f + 0.18f * j2;
        sp.wheelR = 0.24f + 0.02f * j1;
        break;
      case VK_SCOOTER:
        sp.length = 1.72f + 0.18f * j0;
        sp.width = 0.68f + 0.09f * j1;
        sp.height = 1.12f + 0.14f * j2;
        sp.wheelR = 0.23f + 0.02f * j1;
        break;
      case VK_UNDERBONE:
        sp.length = 1.88f + 0.16f * j0;
        sp.width = 0.70f + 0.10f * j1;
        sp.height = 1.16f + 0.14f * j2;
        sp.wheelR = 0.25f + 0.03f * j1;
        break;
      case VK_SPORT:
        sp.length = 2.02f + 0.18f * j0;
        sp.width = 0.74f + 0.10f * j1;
        sp.height = 1.14f + 0.14f * j2;
        sp.wheelR = 0.29f + 0.02f * j1;
        break;
      case VK_TOURING:
      default:
        sp.length = 2.18f + 0.18f * j0;
        sp.width = 0.82f + 0.12f * j1;
        sp.height = 1.26f + 0.16f * j2;
        sp.wheelR = 0.29f + 0.02f * j1;
        break;
    }
    gSpec[i] = sp;

    const uint32_t ps = static_cast<uint32_t>(i) * 2246822519u + 0x51ed270bu;
    gPed[i].height = 1.50f + 0.42f * unit(ps, 3);
    gPed[i].build = 0.80f + 0.45f * unit(ps, 4);
  }
}

}  // namespace

int vehicleFirstOfKind(VehicleKind kind) {
  ensureTables();
  return gFirst[kind];
}

int vehicleKindCount(VehicleKind kind) {
  ensureTables();
  return gCount[kind];
}

const VehicleSpec& vehicleSpec(int variant) {
  ensureTables();
  if (variant < 0) variant = 0;
  if (variant >= kVehicleVariants) variant = kVehicleVariants - 1;
  return gSpec[variant];
}

const PedSpec& pedSpec(int variant) {
  ensureTables();
  if (variant < 0) variant = 0;
  if (variant >= kPedVariants) variant = kPedVariants - 1;
  return gPed[variant];
}

// -------------------------------------------------------------- palettes ---
Palette vehiclePalette(int variant) {
  static const float kPaint[][3] = {
      {0.86f, 0.86f, 0.87f},   // white
      {0.62f, 0.64f, 0.67f},   // silver
      {0.05f, 0.05f, 0.06f},   // black
      {0.30f, 0.31f, 0.33f},   // graphite
      {0.55f, 0.06f, 0.06f},   // red
      {0.06f, 0.14f, 0.42f},   // blue
      {0.09f, 0.28f, 0.17f},   // dark green
      {0.78f, 0.62f, 0.10f},   // taxi gold
      {0.60f, 0.60f, 0.56f},   // beige
      {0.35f, 0.08f, 0.22f},   // maroon
      {0.10f, 0.34f, 0.40f},   // teal
      {0.72f, 0.30f, 0.06f},   // orange
  };
  const uint32_t s = static_cast<uint32_t>(variant) * 2654435761u + 0x2468aceu;
  Palette p;
  const float* c = kPaint[mix(s) % 12u];
  p.paint[0] = c[0];
  p.paint[1] = c[1];
  p.paint[2] = c[2];
  const float t = 0.55f + 0.45f * unit(s, 1);
  p.trim[0] = 0.30f * t;
  p.trim[1] = 0.31f * t;
  p.trim[2] = 0.34f * t;
  p.skin[0] = 0.62f;
  p.skin[1] = 0.46f;
  p.skin[2] = 0.34f;
  return p;
}

Palette pedPalette(int variant) {
  // Cambodian skin tones: light brown to deep brown.
  static const float kSkin[][3] = {
      {0.74f, 0.55f, 0.40f}, {0.68f, 0.49f, 0.35f}, {0.61f, 0.43f, 0.30f},
      {0.54f, 0.38f, 0.26f}, {0.47f, 0.33f, 0.22f}, {0.40f, 0.28f, 0.19f},
  };
  static const float kShirt[][3] = {
      {0.90f, 0.90f, 0.92f}, {0.10f, 0.12f, 0.16f}, {0.55f, 0.08f, 0.10f},
      {0.12f, 0.22f, 0.48f}, {0.16f, 0.38f, 0.26f}, {0.78f, 0.62f, 0.16f},
      {0.42f, 0.20f, 0.48f}, {0.20f, 0.48f, 0.62f}, {0.72f, 0.74f, 0.78f},
      {0.86f, 0.46f, 0.18f}, {0.28f, 0.30f, 0.34f}, {0.62f, 0.20f, 0.32f},
  };
  static const float kPants[][3] = {
      {0.09f, 0.10f, 0.14f}, {0.18f, 0.20f, 0.28f}, {0.26f, 0.28f, 0.32f},
      {0.34f, 0.26f, 0.18f}, {0.12f, 0.16f, 0.22f}, {0.46f, 0.46f, 0.48f},
  };
  static const float kHair[][3] = {
      {0.04f, 0.03f, 0.03f}, {0.10f, 0.07f, 0.05f}, {0.18f, 0.12f, 0.08f},
      {0.30f, 0.24f, 0.20f},
  };
  const uint32_t s = static_cast<uint32_t>(variant) * 2246822519u + 0x9E3779B9u;
  Palette p;
  const float* sk = kSkin[mix(s + 11u) % 6u];
  const float* sh = kShirt[mix(s + 23u) % 12u];
  const float* pt = kPants[mix(s + 37u) % 6u];
  const float* hr = kHair[mix(s + 53u) % 4u];
  std::memcpy(p.paint, sh, sizeof(p.paint));
  std::memcpy(p.skin, sk, sizeof(p.skin));
  std::memcpy(p.trim, pt, sizeof(p.trim));
  std::memcpy(p.hair, hr, sizeof(p.hair));
  return p;
}

// -------------------------------------------------------------- vehicles ---
void buildVehicleMesh(int variant, MeshData* out) {
  out->v.clear();
  const VehicleSpec& sp = vehicleSpec(variant);
  MB m{&out->v};
  const float L = sp.length, W = sp.width, H = sp.height, R = sp.wheelR;
  const float hw = W * 0.5f, hl = L * 0.5f;
  // Wheels sit flush with the body sides so they are visible from the road.
  const float wheelX = hw - (sp.kind >= VK_TUKTUK ? 0.02f : 0.015f);
  const float wheelW = sp.kind >= VK_TUKTUK ? 0.055f : (sp.kind >= VK_TRUCK ? 0.16f : 0.115f);

  auto wheels = [&](float front, float rear, float r) {
    for (int sx = -1; sx <= 1; sx += 2) {
      m.wheel(sx * wheelX, r, front, r, wheelW, static_cast<float>(sx));
      m.wheel(sx * wheelX, r, rear, r, wheelW, static_cast<float>(sx));
    }
  };
  auto tailLights = [&](float y, float z) {
    m.box(-hw + 0.20f, y, z, 0.155f, 0.055f, 0.035f, MAT_TAIL);
    m.box(hw - 0.20f, y, z, 0.155f, 0.055f, 0.035f, MAT_TAIL);
  };
  auto headLights = [&](float y, float z) {
    m.box(-hw + 0.20f, y, z, 0.16f, 0.065f, 0.035f, MAT_HEAD);
    m.box(hw - 0.20f, y, z, 0.16f, 0.065f, 0.035f, MAT_HEAD);
  };
  auto plate = [&](float y, float z) {
    m.box(0.0f, y, z, 0.20f, 0.055f, 0.02f, MAT_CHROME);
  };

  switch (sp.kind) {
    case VK_SEDAN:
    case VK_SUV:
    case VK_PICKUP: {
      const bool suv = sp.kind == VK_SUV;
      const bool pickup = sp.kind == VK_PICKUP;
      // The body floor sits above the axle line so the wheels stay visible.
      const float floorY = R * 0.86f;
      const float beltY = H * (suv ? 0.56f : 0.60f);
      const float cabFront = pickup ? hl - 0.02f : hl * 0.36f;
      const float cabBack = pickup ? hl - L * 0.44f : -hl * 0.46f;
      const float cabZ = (cabFront + cabBack) * 0.5f;
      const float cabHalf = (cabFront - cabBack) * 0.5f;
      m.box(0, (floorY + beltY) * 0.5f, 0, hw, (beltY - floorY) * 0.5f, hl, MAT_PAINT);
      if (!pickup) {
        // Bonnet and boot shoulders are part of the lower body.
      }
      m.box(0, (beltY + H - 0.06f) * 0.5f, cabZ, hw * 0.90f,
            (H - 0.06f - beltY) * 0.5f, cabHalf * 0.93f, MAT_GLASS);
      m.box(0, H - 0.03f, cabZ, hw * 0.94f, 0.03f, cabHalf, MAT_PAINT);
      // Pillars.
      for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
          m.box(sx * hw * 0.885f, (beltY + H) * 0.5f, cabZ + sz * cabHalf * 0.94f,
                0.05f, (H - beltY) * 0.5f, 0.055f, MAT_PAINT);
        }
        m.box(sx * hw * 0.885f, (beltY + H) * 0.5f, cabZ, 0.04f, (H - beltY) * 0.45f,
              0.045f, MAT_PAINT);
      }
      if (suv) {
        for (int sx = -1; sx <= 1; sx += 2)
          m.box(sx * hw * 0.7f, H + 0.035f, cabZ, 0.035f, 0.035f, cabHalf * 0.95f,
                MAT_CHROME);
      }
      if (pickup) {
        // Open cargo bed with side walls and a tailgate.
        const float bedFront = cabBack - 0.05f;
        const float bedBack = -hl + 0.12f;
        const float bedFloor = floorY + 0.06f;
        m.box(0, bedFloor, (bedFront + bedBack) * 0.5f, hw, 0.05f,
              (bedFront - bedBack) * 0.5f, MAT_METAL);
        for (int sx = -1; sx <= 1; sx += 2)
          m.box(sx * (hw - 0.05f), bedFloor + 0.20f, (bedFront + bedBack) * 0.5f, 0.05f,
                0.20f, (bedFront - bedBack) * 0.5f, MAT_PAINT);
        m.box(0, bedFloor + 0.20f, bedBack + 0.03f, hw, 0.20f, 0.05f, MAT_PAINT);
        m.box(0, bedFloor + 0.20f, bedFront - 0.03f, hw, 0.20f, 0.05f, MAT_PAINT);
        // Roll bar.
        m.box(0, H * 0.86f, cabBack + 0.22f, hw * 0.95f, 0.045f, 0.045f, MAT_CHROME);
      }
      // Bumpers, grille, lights, mirrors.
      m.box(0, floorY + 0.08f, hl - 0.03f, hw * 0.99f, 0.11f, 0.07f, MAT_RUBBER);
      m.box(0, floorY + 0.08f, -hl + 0.03f, hw * 0.99f, 0.11f, 0.07f, MAT_RUBBER);
      m.box(0, floorY + 0.34f, hl - 0.02f, hw * 0.55f, 0.12f, 0.04f, MAT_CHROME);
      headLights(beltY - 0.16f, hl - 0.01f);
      tailLights(beltY - 0.14f, -hl + 0.01f);
      plate(floorY + 0.22f, hl + 0.02f);
      for (int sx = -1; sx <= 1; sx += 2)
        m.box(sx * (hw + 0.06f), beltY + 0.02f, cabFront - 0.18f, 0.06f, 0.05f, 0.10f,
              MAT_PAINT);
      wheels(hl - R * 1.15f, -hl + R * 1.15f, R);
      break;
    }
    case VK_VAN:
    case VK_MINIBUS:
    case VK_BUS: {
      const bool bus = sp.kind == VK_BUS;
      const float floorY = R * 0.80f;
      const float beltY = bus ? H * 0.42f : H * 0.46f;
      m.box(0, (floorY + H) * 0.5f, 0, hw, (H - floorY) * 0.5f, hl, MAT_PAINT);
      // Window band: slightly inside the body, with painted pillars on top.
      const float bandTop = H - (bus ? 0.16f : 0.10f);
      m.box(0, (beltY + bandTop) * 0.5f, 0, hw * 1.002f, (bandTop - beltY) * 0.5f,
            hl * 0.985f, MAT_GLASS);
      const float pillarStep = bus ? 2.1f : 1.35f;
      for (float z = -hl + 0.8f; z <= hl - 0.4f; z += pillarStep) {
        m.box(0, (beltY + bandTop) * 0.5f, z, hw * 1.004f, (bandTop - beltY) * 0.5f,
              0.06f, MAT_PAINT);
      }
      // Skirt line, bumpers, lights.
      m.box(0, floorY + 0.10f, hl - 0.03f, hw * 0.99f, 0.12f, 0.06f, MAT_RUBBER);
      m.box(0, floorY + 0.10f, -hl + 0.03f, hw * 0.99f, 0.12f, 0.06f, MAT_RUBBER);
      headLights(floorY + 0.42f, hl - 0.01f);
      tailLights(floorY + 0.55f, -hl + 0.01f);
      // Destination sign over the windscreen for buses and minibuses.
      if (bus || sp.kind == VK_MINIBUS)
        m.box(0, H - 0.12f, hl - 0.01f, hw * 0.55f, 0.06f, 0.03f, MAT_HEAD);
      wheels(hl - R * 1.25f, -hl + R * 1.35f, R);
      if (bus) {
        // Second rear axle.
        for (int sx = -1; sx <= 1; sx += 2)
          m.wheel(sx * wheelX, R, -hl + R * 2.9f, R, wheelW, static_cast<float>(sx));
      }
      break;
    }
    case VK_TRUCK: {
      const float floorY = R * 0.78f;
      const float cabBack = hl - L * 0.34f;
      m.box(0, (floorY + H * 0.62f) * 0.5f, (cabBack + hl) * 0.5f, hw,
            (H * 0.62f - floorY) * 0.5f, (hl - cabBack) * 0.5f, MAT_PAINT);
      m.box(0, (H * 0.62f + H * 0.70f) * 0.5f, hl - 0.55f, hw * 0.94f,
            (H * 0.70f - H * 0.62f) * 0.5f, (hl - cabBack) * 0.42f, MAT_GLASS);
      m.box(0, H * 0.715f, hl - 0.55f, hw * 0.92f, 0.03f, (hl - cabBack) * 0.45f,
            MAT_PAINT);
      // Cargo box.
      const float boxFront = cabBack - 0.05f;
      const float boxBack = -hl + 0.15f;
      m.box(0, floorY + 0.30f, (boxFront + boxBack) * 0.5f, hw * 1.01f, 0.08f,
            (boxFront - boxBack) * 0.5f, MAT_METAL);
      m.box(0, (floorY + 0.4f + H) * 0.5f, (boxFront + boxBack) * 0.5f, hw, (H - floorY - 0.4f) * 0.5f,
            (boxFront - boxBack) * 0.5f, MAT_METAL);
      headLights(floorY + 0.45f, hl - 0.01f);
      tailLights(floorY + 0.55f, -hl + 0.16f);
      m.box(0, floorY + 0.16f, hl - 0.02f, hw * 0.99f, 0.14f, 0.07f, MAT_RUBBER);
      wheels(hl - R * 1.2f, -hl + R * 1.6f, R);
      for (int sx = -1; sx <= 1; sx += 2)
        m.wheel(sx * wheelX, R, -hl + R * 3.0f, R, wheelW, static_cast<float>(sx));
      break;
    }
    case VK_TUKTUK: {
      const float floorY = 0.36f;
      // Passenger cabin at the back, driver canopy at the front.
      m.box(0, 0.18f, 0.0f, hw * 0.96f, 0.06f, hl * 0.92f, MAT_METAL);
      m.box(0, (floorY + H) * 0.5f, -hl * 0.35f, hw * 0.96f, (H - floorY) * 0.5f,
            hl * 0.42f, MAT_PAINT);
      m.box(0, H - 0.06f, 0.0f, hw, 0.06f, hl * 0.95f, MAT_PAINT);
      // Front shield and driver bench.
      m.box(0, floorY + 0.34f, hl * 0.72f, hw * 0.96f, 0.34f, 0.05f, MAT_PAINT);
      m.box(0, floorY - 0.02f, 0.0f, hw * 0.92f, 0.06f, hl * 0.30f, MAT_RUBBER);
      for (int sx = -1; sx <= 1; sx += 2) {
        m.box(sx * hw * 0.98f, (floorY + H) * 0.5f, 0.0f, 0.04f, (H - floorY) * 0.5f,
              hl * 0.92f, MAT_CHROME);
      }
      m.box(0, floorY + 0.36f, hl * 0.85f, 0.16f, 0.10f, 0.05f, MAT_HEAD);
      // Three wheels: one at the front, two at the back.
      for (int sx = -1; sx <= 1; sx += 2)
        m.wheel(sx * wheelX, R, -hl * 0.55f, R, wheelW, static_cast<float>(sx));
      m.wheel(0.0f, R, hl * 0.86f, R, 0.06f, 1.0f);
      break;
    }
    default: {
      // Motorcycles: scooter, underbone, sport and touring.
      const float frontZ = hl * 0.62f, rearZ = -hl * 0.62f;
      const bool sport = sp.kind == VK_SPORT;
      const bool touring = sp.kind == VK_TOURING;
      m.wheel(0.0f, R, frontZ, R, 0.055f, 1.0f);
      m.wheel(0.0f, R, rearZ, R, 0.07f, 1.0f);
      const float deckY = R + 0.06f;
      // Engine / frame.
      m.box(0, deckY + 0.16f, 0.0f, W * 0.28f, 0.18f, hl * 0.34f, MAT_METAL);
      // Seat.
      m.box(0, deckY + 0.38f, -hl * 0.18f, W * 0.24f, 0.075f, hl * 0.30f, MAT_RUBBER);
      // Body panels / fuel tank.
      m.box(0, deckY + 0.34f, hl * 0.18f, W * 0.26f, 0.14f, hl * 0.20f, MAT_PAINT);
      // Front fork and handlebar.
      m.box(0, deckY + 0.30f, frontZ - 0.03f, 0.035f, 0.30f, 0.035f, MAT_CHROME);
      m.box(0, deckY + 0.62f, frontZ - 0.06f, W * 0.46f, 0.022f, 0.022f, MAT_CHROME);
      // Windscreen / front shield.
      if (sport) {
        m.box(0, deckY + 0.44f, hl * 0.60f, W * 0.32f, 0.20f, 0.10f, MAT_PAINT);
        m.box(0, deckY + 0.50f, hl * 0.30f, W * 0.28f, 0.16f, 0.14f, MAT_GLASS);
      } else if (touring) {
        m.box(0, deckY + 0.70f, hl * 0.55f, W * 0.36f, 0.24f, 0.03f, MAT_GLASS);
        for (int sx = -1; sx <= 1; sx += 2)
          m.box(sx * (W * 0.36f), deckY + 0.36f, rearZ + 0.16f, 0.10f, 0.14f, 0.20f,
                MAT_METAL);
      } else {
        m.box(0, deckY + 0.44f, hl * 0.62f, W * 0.30f, 0.22f, 0.04f, MAT_PAINT);
      }
      // Scarf of the rider / headlight / mirrors.
      m.box(0, deckY + 0.60f, hl * 0.66f, 0.075f, 0.055f, 0.03f, MAT_HEAD);
      m.box(0, deckY + 0.44f, rearZ + 0.02f, W * 0.30f, 0.05f, 0.03f, MAT_TAIL);
      for (int sx = -1; sx <= 1; sx += 2)
        m.box(sx * W * 0.30f, deckY + 0.72f, frontZ - 0.10f, 0.03f, 0.03f, 0.02f,
              MAT_CHROME);
      // Rider legs give the bike a sense of scale (static, not animated).
      if (!sport && !touring) {
        for (int sx = -1; sx <= 1; sx += 2)
          m.box(sx * W * 0.22f, deckY + 0.22f, hl * 0.06f, 0.055f, 0.14f, 0.075f,
                MAT_PANTS);
      }
      break;
    }
  }
}

// ----------------------------------------------------------- pedestrians ---
void buildPedMesh(int variant, MeshData* out) {
  out->v.clear();
  const PedSpec& sp = pedSpec(variant);
  const uint32_t h = static_cast<uint32_t>(variant) * 2654435761u + 0x31415927u;
  auto bit = [&](int i) { return ((h >> i) & 1u) != 0u; };
  MB m{&out->v};

  const float u = sp.height / 1.75f;
  const float b = sp.build;
  const float hipY = sp.height * 0.49f;
  const float shoulderY = sp.height * 0.81f;
  const float headH = sp.height * 0.135f;
  const float headR = headH * 0.5f;
  const float tw = 0.150f * b * u;
  const float td = 0.092f * b * u;
  const float torsoR = (tw + td) * 0.62f;
  const float legR = 0.058f * b * u;
  const float legX = tw * 0.52f;
  const float armR = 0.040f * b * u;
  const float armL = (shoulderY - hipY) * 0.94f;

  // Round body parts: tubes instead of boxes, so a person no longer reads as
  // a stack of cubes. The limbs keep their bones and swing when walking.
  m.tubeY(0, hipY, shoulderY, 0, torsoR * 0.92f, torsoR * 1.06f, 10, MAT_CLOTH);
  m.tubeY(0, hipY - 0.035f, hipY + 0.05f, 0, torsoR * 0.96f, torsoR * 0.96f, 10,
          MAT_PANTS);
  m.tubeY(0, shoulderY - 0.03f, shoulderY + 0.035f, 0, torsoR * 1.08f, torsoR * 0.86f, 10,
          MAT_CLOTH);

  // Legs.
  for (int s = -1; s <= 1; s += 2) {
    const float piv[3] = {s * legX, hipY, 0.0f};
    const float bone = s < 0 ? BONE_LEG_L : BONE_LEG_R;
    const float len = hipY - 0.06f;
    m.tubeY(s * legX, hipY - len, hipY, 0, legR * 0.80f, legR, 8, MAT_PANTS, bone, piv);
    m.box(s * legX, 0.045f, 0.045f, legR * 1.05f, 0.045f, legR * 2.3f,
          bit(2) ? MAT_PANTS : MAT_RUBBER, bone, piv);
  }
  // Arms.
  for (int s = -1; s <= 1; s += 2) {
    const float piv[3] = {s * (tw + armR * 0.7f), shoulderY - 0.01f, 0.0f};
    const float bone = s < 0 ? BONE_ARM_L : BONE_ARM_R;
    m.tubeY(s * (tw + armR * 0.7f), shoulderY - armL, shoulderY, 0, armR * 0.82f, armR,
            8, bit(3) ? MAT_CLOTH : MAT_SKIN, bone, piv);
    m.tubeY(s * (tw + armR * 0.7f), shoulderY - armL - 0.06f, shoulderY - armL, 0.01f,
            armR * 0.95f, armR * 0.80f, 8, MAT_SKIN, bone, piv);
  }

  // Neck, head and hair.
  m.tubeY(0, shoulderY, shoulderY + 0.06f, 0, 0.046f * u, 0.042f * u, 8, MAT_SKIN);
  const float headY = shoulderY + headH * 0.55f;
  m.tubeY(0, headY - headH * 0.50f, headY + headH * 0.34f, 0.004f, headR * 0.84f,
          headR * 0.92f, 10, MAT_SKIN);
  m.tubeY(0, headY + headH * 0.30f, headY + headH * 0.54f, 0.004f, headR * 0.92f,
          headR * 0.40f, 10, MAT_HAIR);
  if (bit(4)) {
    m.tubeY(0, headY - headH * 0.55f, headY + headH * 0.42f, -headR * 0.70f,
            headR * 0.52f, headR * 0.60f, 8, MAT_HAIR);   // long hair
  }

  switch (variant % 6) {
    case 1:   // cap with a brim
      m.tubeY(0, headY + headH * 0.40f, headY + headH * 0.58f, 0.004f, headR * 0.98f,
              headR * 0.78f, 10, MAT_CLOTH);
      m.box(0, headY + headH * 0.40f, headR * 0.92f, headR * 0.92f, 0.014f, headR * 0.32f,
            MAT_CLOTH);
      break;
    case 2:   // backpack
      m.box(0, (hipY + shoulderY) * 0.52f, -td - 0.085f * u, tw * 0.62f,
            (shoulderY - hipY) * 0.30f, 0.075f * u, MAT_METAL);
      break;
    case 3:   // shoulder bag
      m.box(tw * 0.9f, hipY + 0.10f, 0.02f, 0.05f, 0.09f, 0.10f, MAT_RUBBER);
      break;
    case 4:   // krama scarf around the neck
      m.tubeY(0, shoulderY + 0.005f, shoulderY + 0.08f, 0, torsoR * 0.72f,
              torsoR * 0.62f, 10, MAT_PANTS);
      break;
    case 5:   // sarong / long skirt
      m.tubeY(0, hipY * 0.26f, hipY + 0.02f, 0, torsoR * 1.16f, torsoR * 0.98f, 10,
              MAT_CLOTH);
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------- player ---
void buildPlayerMesh(int style, MeshData* out) {
  out->v.clear();
  MB m{&out->v};
  const bool white = style != 0;
  const float H = 1.80f;
  const float hipY = H * 0.50f;
  const float shoulderY = H * 0.82f;
  const float headH = H * 0.145f;
  const float headR = headH * 0.50f;
  const float tw = 0.160f;
  const float td = 0.098f;
  const float torsoR = (tw + td) * 0.62f;
  const float legR = 0.062f;
  const float legX = tw * 0.52f;
  const float armR = 0.042f;
  const float armL = (shoulderY - hipY) * 0.96f;
  (void)white;

  // Torso: chest slightly wider than the waist, a shoulder yoke on top.
  m.tubeY(0, hipY, shoulderY, 0, torsoR * 0.94f, torsoR * 1.08f, 12, MAT_CLOTH);
  m.tubeY(0, hipY - 0.05f, hipY + 0.06f, 0, torsoR * 1.00f, torsoR * 1.00f, 12,
          MAT_PANTS);
  m.tubeY(0, shoulderY - 0.04f, shoulderY + 0.05f, 0, torsoR * 1.10f, torsoR * 0.80f,
          12, MAT_CLOTH);
  // Collar: a thin ring in the shirt colour, darker than the chest.
  m.tubeY(0, shoulderY + 0.02f, shoulderY + 0.07f, 0, torsoR * 0.44f, torsoR * 0.40f,
          10, MAT_PANTS);
  // Belt.
  m.tubeY(0, hipY + 0.02f, hipY + 0.075f, 0, torsoR * 1.00f, torsoR * 1.00f, 12,
          MAT_RUBBER);

  // Legs in jeans, with a knee break and proper sneakers.
  for (int s = -1; s <= 1; s += 2) {
    const float piv[3] = {s * legX, hipY, 0.0f};
    const float bone = s < 0 ? BONE_LEG_L : BONE_LEG_R;
    m.tubeY(s * legX, hipY - 0.45f, hipY, 0, legR * 0.86f, legR * 1.04f, 9, MAT_PANTS,
            bone, piv);
    m.tubeY(s * legX, 0.10f, hipY - 0.45f, 0, legR * 0.80f, legR * 0.86f, 9, MAT_PANTS,
            bone, piv);
    m.box(s * legX, 0.050f, 0.040f, legR * 1.02f, 0.050f, legR * 2.4f, MAT_RUBBER, bone,
          piv);
    m.box(s * legX, 0.025f, 0.040f, legR * 1.06f, 0.020f, legR * 2.5f, MAT_CHROME, bone,
          piv);
  }
  // Arms: short sleeves, so the forearm is skin.
  for (int s = -1; s <= 1; s += 2) {
    const float piv[3] = {s * (tw + armR * 0.75f), shoulderY - 0.02f, 0.0f};
    const float bone = s < 0 ? BONE_ARM_L : BONE_ARM_R;
    m.tubeY(s * (tw + armR * 0.75f), shoulderY - 0.20f, shoulderY + 0.02f, 0,
            armR * 1.25f, armR * 1.15f, 9, MAT_CLOTH, bone, piv);
    m.tubeY(s * (tw + armR * 0.75f), shoulderY - armL, shoulderY - 0.20f, 0, armR * 0.84f,
            armR * 0.98f, 9, MAT_SKIN, bone, piv);
    m.tubeY(s * (tw + armR * 0.75f), shoulderY - armL - 0.075f, shoulderY - armL, 0.012f,
            armR * 0.96f, armR * 0.84f, 9, MAT_SKIN, bone, piv);
  }

  // Neck, head, short fringe and a clean side fade.
  m.tubeY(0, shoulderY, shoulderY + 0.075f, 0, 0.048f, 0.044f, 9, MAT_SKIN);
  const float headY = shoulderY + headH * 0.58f;
  m.tubeY(0, headY - headH * 0.50f, headY + headH * 0.36f, 0.005f, headR * 0.86f,
          headR * 0.94f, 12, MAT_SKIN);
  m.tubeY(0, headY + headH * 0.24f, headY + headH * 0.56f, 0.005f, headR * 0.95f,
          headR * 0.46f, 12, MAT_HAIR);
  m.box(0, headY + headH * 0.30f, headR * 0.72f, headR * 0.78f, 0.016f, headR * 0.28f,
        MAT_HAIR);
  // Ears.
  for (int s = -1; s <= 1; s += 2)
    m.box(s * headR * 0.90f, headY + headH * 0.10f, 0.0f, 0.012f, 0.028f, 0.018f,
          MAT_SKIN);
  // Shoulder bag: a Khmer street look, and it reads at a distance.
  m.box(tw * 0.95f, hipY + 0.16f, -0.02f, 0.055f, 0.11f, 0.075f, MAT_RUBBER);
  m.box(0.02f, shoulderY - 0.10f, -td - 0.01f, tw * 0.72f, 0.014f, 0.012f, MAT_RUBBER);
}

// -------------------------------------------------------------- airliner ---
void buildPlaneMesh(int variant, MeshData* out) {
  out->v.clear();
  MB m{&out->v};
  const bool wide = variant == 1;
  const float len = wide ? 52.0f : 34.0f;
  const float rad = wide ? 2.85f : 1.95f;
  const float span = wide ? 48.0f : 33.0f;
  const float halfL = len * 0.5f;

  // Fuselage: nose cone, constant barrel, tail cone.
  m.tubeZ(0, rad, halfL - 4.2f, halfL - 0.5f, rad * 0.55f, rad * 0.98f, 14, MAT_METAL);
  m.tubeZ(0, rad, -halfL + 5.0f, halfL - 4.2f, rad, rad, 14, MAT_METAL);
  m.tubeZ(0, rad, -halfL + 0.6f, -halfL + 5.0f, rad * 0.30f, rad, 14, MAT_METAL);
  // Cockpit glazing.
  m.box(0, rad + 0.55f, halfL - 3.3f, rad * 0.55f, 0.30f, 1.1f, MAT_GLASS);
  // Cabin windows: a dark strip on both sides.
  for (int s = -1; s <= 1; s += 2)
    m.box(s * (rad * 0.99f), rad + 0.25f, 0.0f, 0.02f, 0.16f, halfL * 0.62f, MAT_GLASS);

  // Wings: tapered plates with a slight sweep, both sides.
  for (int s = -1; s <= 1; s += 2) {
    const float rootX = rad * 0.6f, tipX = span * 0.5f;
    const float rootZ0 = 0.6f, rootZ1 = 4.4f;     // wing root chord
    const float tipZ0 = -2.6f, tipZ1 = -0.4f;     // swept tips
    const float y = rad * 0.18f, th = 0.32f;
    const float a0[3] = {s * rootX, y, rootZ1};
    const float a1[3] = {s * tipX, y, tipZ1};
    const float a2[3] = {s * tipX, y, tipZ0};
    const float a3[3] = {s * rootX, y, rootZ0};
    m.quad(a0, a1, a2, a3, 0, 1, 0, MAT_METAL, BONE_STATIC, kZero);
    const float b0[3] = {s * rootX, y - th, rootZ1};
    const float b1[3] = {s * tipX, y - th, tipZ1};
    const float b2[3] = {s * tipX, y - th, tipZ0};
    const float b3[3] = {s * rootX, y - th, rootZ0};
    m.quad(b3, b2, b1, b0, 0, -1, 0, MAT_METAL, BONE_STATIC, kZero);
    // Leading / trailing edge strips.
    m.quad(a0, b0, b1, a1, 0, 0, 1, MAT_METAL, BONE_STATIC, kZero);
    m.quad(a2, b2, b3, a3, 0, 0, -1, MAT_METAL, BONE_STATIC, kZero);
    m.quad(a1, b1, b2, a2, s, 0, 0, MAT_METAL, BONE_STATIC, kZero);
    // Engine nacelle under the wing.
    const float ex = s * span * 0.26f;
    const float ez = 2.2f;
    m.tubeZ(ex, y - 1.1f, ez - 2.6f, ez + 1.6f, 1.05f, 0.92f, 10, MAT_CHROME);
    m.box(ex, y - 1.1f, ez + 1.65f, 0.92f, 0.92f, 0.08f, MAT_RUBBER);
    // Winglet.
    m.box(s * (tipX - 0.1f), y + 1.1f, tipZ0 + 0.5f, 0.12f, 1.1f, 1.1f, MAT_METAL);
  }

  // Tail fin and horizontal stabiliser.
  {
    const float tz = -halfL + 3.6f;
    const float f0[3] = {-0.22f, rad + 0.2f, tz - 2.4f};
    const float f1[3] = {0.22f, rad + 0.2f, tz - 2.4f};
    const float f2[3] = {0.16f, rad + 6.2f, tz - 4.4f};
    const float f3[3] = {-0.16f, rad + 6.2f, tz - 4.4f};
    m.quad(f0, f1, f2, f3, 0, 0, -1, MAT_METAL, BONE_STATIC, kZero);
    m.quad(f3, f2, f1, f0, 0, 0, 1, MAT_METAL, BONE_STATIC, kZero);
    m.quad(f0, f3, f2, f1, 0.0f, 1, 0, MAT_METAL, BONE_STATIC, kZero);
    for (int s = -1; s <= 1; s += 2) {
      const float h0[3] = {0.0f, rad + 0.1f, tz - 0.6f};
      const float h1[3] = {s * span * 0.17f, rad + 0.1f, tz - 2.8f};
      const float h2[3] = {s * span * 0.17f, rad + 0.1f, tz - 3.4f};
      const float h3[3] = {0.0f, rad + 0.1f, tz - 1.4f};
      m.quad(h0, h1, h2, h3, 0, 1, 0, MAT_METAL, BONE_STATIC, kZero);
      m.quad(h3, h2, h1, h0, 0, -1, 0, MAT_METAL, BONE_STATIC, kZero);
    }
  }
  // Belly fairing and landing gear doors, so the shape is not a bare tube.
  m.box(0, -0.2f, 0.0f, rad * 0.72f, 0.55f, halfL * 0.45f, MAT_METAL);
  for (int s = -1; s <= 1; s += 2)
    m.box(s * rad * 0.45f, -0.75f, 0.0f, 0.35f, 0.10f, halfL * 0.20f, MAT_RUBBER);
}

}  // namespace pp
