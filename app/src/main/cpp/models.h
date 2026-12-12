// Procedural, PBR-shaded 3D models for the game: 100 vehicle variants, 100
// pedestrian variants and the airliners over the city.
//
// Vertex layout (13 floats):
//   pos.xyz, normal.xyz, uv.xy, material, bone, pivot.xyz
//
// The pivot + bone let the GPU animate legs, arms and wheels with one draw
// call per model variant (see kPbrVS in render_gl.cpp).
#pragma once

#include <cstdint>
#include <vector>

namespace pp {

constexpr int kMeshStride = 13;

// Material ids; must match the branches in kPbrFS.
enum MeshMat : int {
  MAT_PAINT = 0,   // body paint, tinted with the instance paint colour
  MAT_GLASS = 1,
  MAT_RUBBER = 2,
  MAT_CHROME = 3,
  MAT_CLOTH = 4,   // shirt, tinted
  MAT_SKIN = 5,
  MAT_HAIR = 6,
  MAT_HEAD = 7,    // head light (emissive at night)
  MAT_METAL = 8,   // painted metal: truck box, plane skin (instance colour 3)
  MAT_PANTS = 9,   // trousers (instance colour 3)
  MAT_TAIL = 10,   // tail light (emissive red)
};

// Bone ids; must match kPbrVS.
enum MeshBone : int {
  BONE_STATIC = 0,
  BONE_LEG_L = 1,
  BONE_LEG_R = 2,
  BONE_ARM_L = 3,
  BONE_ARM_R = 4,
  BONE_WHEEL = 5,
};

struct MeshData {
  std::vector<float> v;
  size_t vertCount() const { return v.size() / kMeshStride; }
};

enum VehicleKind : uint8_t {
  VK_SEDAN = 0, VK_SUV, VK_PICKUP, VK_VAN, VK_MINIBUS, VK_TRUCK, VK_BUS,
  VK_TUKTUK, VK_SCOOTER, VK_UNDERBONE, VK_SPORT, VK_TOURING,
  VK_KIND_COUNT
};

struct VehicleSpec {
  uint8_t kind = VK_SEDAN;
  float length = 4.8f, width = 1.85f, height = 1.5f, wheelR = 0.33f;
};

struct PedSpec {
  float height = 1.72f;
  float build = 1.0f;
};

struct Palette {
  float paint[3] = {0.8f, 0.8f, 0.82f};   // paint / shirt
  float skin[3] = {0.62f, 0.46f, 0.34f};
  float trim[3] = {0.12f, 0.12f, 0.13f};  // trousers, painted metal
  float hair[3] = {0.06f, 0.05f, 0.04f};
};

// Deterministic tables: index 0..99.
const VehicleSpec& vehicleSpec(int variant);
const PedSpec& pedSpec(int variant);
Palette vehiclePalette(int variant);
Palette pedPalette(int variant);

void buildVehicleMesh(int variant, MeshData* out);
void buildPedMesh(int variant, MeshData* out);
// The player: a taller figure with a short-sleeve shirt, jeans and sneakers.
// style 0 = dark shirt, 1 = white shirt. Better kept apart from the crowd.
void buildPlayerMesh(int style, MeshData* out);
constexpr int kPlayerVariants = 2;
// Passenger jet; variant 0 = narrow body, 1 = wide body.
void buildPlaneMesh(int variant, MeshData* out);

constexpr int kVehicleVariants = 100;
constexpr int kPedVariants = 300;   // Khmer people: faces, clothes and builds
constexpr int kPlaneVariants = 2;

// First and last variant index of each kind (spawning weights use them).
int vehicleFirstOfKind(VehicleKind kind);
int vehicleKindCount(VehicleKind kind);

}  // namespace pp
