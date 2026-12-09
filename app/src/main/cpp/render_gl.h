// OpenGL ES 3 renderer for Phnom Penh Drive.
// Upgraded with AAA-inspired 3D Mesh, PBR Material, Rigged Character, and 4-Level LOD system.
#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "core_game.h"
#include "mesh_character.h"
#include "mesh_environment.h"
#include "mesh_landmarks.h"
#include "mesh_system.h"
#include "mesh_vehicles.h"

namespace pp {

// Reads a file from the APK assets into memory.
using AssetLoader = std::function<bool(const char* path, std::vector<uint8_t>& out)>;

struct HudState {
  float steer = 0.0f;
  float throttle = 0.0f;
  float brake = 0.0f;
  bool gasHeld = false;
  bool brakeHeld = false;
  bool handbrakeHeld = false;
  float minimapRange = 300.0f;   // metres from centre to edge
  bool fullMap = false;
  float fullMapCenterX = 0.0f;
  float fullMapCenterZ = 0.0f;
  float fullMapRange = 1600.0f;
};

struct GpuMesh {
  unsigned int vbo = 0;
  unsigned int ibo = 0;
  int indexCount = 0;
};

class Renderer {
 public:
  bool init(const AssetLoader& loader);
  void shutdown();
  void resize(int width, int height);
  void draw(const Game& game, const HudState& hud, float timeSeconds);

  const char* lastError() const { return error_; }
  int lastDrawnChunks() const { return drawnChunks_; }
  int lastDrawnBuildings() const { return drawnBuildings_; }
  float aspect() const { return height_ > 0 ? static_cast<float>(width_) / height_ : 1.0f; }

 private:
  struct Chunk {
    unsigned int vbo = 0;
    int vertices = 0;
    int buildings = 0;
    float x = 0, z = 0;
    uint32_t lastSeen = 0;
  };

  bool loadTexture(const std::vector<uint8_t>& bytes, unsigned int* tex, bool repeat = false);
  void uploadGpuMesh(const MeshData& src, GpuMesh* out);
  void deleteGpuMesh(GpuMesh* m);
  void uploadPbrLibraries();
  void drawGpuMesh(const GpuMesh& m, const M4& model, const M4& vp);
  void renderShadowPass(const Game& game, const M4& lightVP);
  void drawPbrScene(const Game& game, const HudState& hud, const M4& vp, const M4& lightVP, float night,
                    const V3& sunDir, const V3& dayColor, const V3& fogColor, float timeSeconds);

  bool buildStaticGeometry(const Game& game);
  bool buildChunk(const MapData& map, int cx, int cz, Chunk* out);
  void drawChunks(const Game& game);
  void buildShadowVertices(const Game& game);
  void buildHud(const Game& game, const HudState& hud);

  const char* error_ = "";
  int width_ = 0, height_ = 0;

  unsigned int texProg_ = 0, groundProg_ = 0, waterProg_ = 0, hudProg_ = 0, skyProg_ = 0;
  unsigned int pbrProg_ = 0, shadowProg_ = 0;
  unsigned int shadowFbo_ = 0, shadowDepthTex_ = 0;
  unsigned int facadeTex_ = 0, carTex_ = 0, treeTex_ = 0, actorTex_ = 0;
  unsigned int asphaltTex_ = 0, asphaltNormTex_ = 0, grassTex_ = 0, foliageTex_ = 0, monumentTex_ = 0, glassFacadeTex_ = 0, humanTex_ = 0, humanPackTex_ = 0, vehPackTex_ = 0;
  unsigned int pbrNormTex_ = 0, pbrSurfTex_ = 0;
  unsigned int roadVbo_ = 0, waterVbo_ = 0, groundVbo_ = 0, fullVbo_ = 0;
  unsigned int hudVbo_ = 0, minimapVbo_ = 0, shadowVbo_ = 0;
  unsigned int charVbo_ = 0, charIbo_ = 0;
  int roadVerts_ = 0, waterVerts_ = 0, minimapVerts_ = 0;

  std::unordered_map<uint64_t, Chunk> chunks_;  // keyed by map grid cell
  uint32_t frame_ = 0;
  int drawnChunks_ = 0, drawnBuildings_ = 0;

  // 3D Mesh Libraries + GPU LOD caches
  VehicleMeshLibrary vehLib_;
  CharacterRig charRig_;
  LandmarkLibrary landmarkLib_;
  EnvironmentMeshLibrary envLib_;

  struct VehicleGpuLODs {
    GpuMesh body[LOD_COUNT];
    GpuMesh wheel[LOD_COUNT];
  };
  std::vector<VehicleGpuLODs> vehGpu_;
  std::vector<std::array<GpuMesh, 3>> vehPackGpu_;
  GpuMesh propGpu_[PROP_COUNT][LOD_COUNT];
  GpuMesh airplaneGpu_[LOD_COUNT];
  std::vector<std::array<GpuMesh, LOD_COUNT>> landmarkGpu_;
  GpuMesh powerLinesGpu_;
  GpuMesh bridgesGpu_;
  bool envPopulated_ = false;
  std::vector<PropInstance> propInstances_;

  // Scratch buffers reused every frame
  std::vector<float> hudVerts_;
  std::vector<float> shadowVerts_;
  MeshData charBatch_;

  // Uniforms (locations cached at init)
  int uTexMvp_ = -1, uTexTex_ = -1, uTexCam_ = -1, uTexFog_ = -1, uTexFogColor_ = -1,
      uTexAlpha_ = -1, uTexDay_ = -1, uTexNight_ = -1, uTexLightVP_ = -1, uTexShadowTex_ = -1, uTexAsphalt_ = -1, uTexAsphaltNorm_ = -1;
  int uGroundMvp_ = -1, uGroundCam_ = -1, uGroundFog_ = -1, uGroundFogColor_ = -1, uGroundGrass_ = -1;
  int uWaterMvp_ = -1, uWaterCam_ = -1, uWaterTime_ = -1, uWaterFog_ = -1, uWaterFogColor_ = -1, uWaterPlayer_ = -1;
  int uHudMvp_ = -1, uHudClip_ = -1;
  int uSkySun_ = -1, uSkyAspect_ = -1, uSkyNight_ = -1;

  // PBR & Shadow shader uniforms
  int uPbrMvp_ = -1, uPbrModel_ = -1, uPbrLightVP_ = -1, uPbrCam_ = -1, uPbrSun_ = -1;
  int uPbrDay_ = -1, uPbrFogColor_ = -1, uPbrFog_ = -1, uPbrNight_ = -1;
  int uPbrNormTex_ = -1, uPbrSurfTex_ = -1, uPbrShadowTex_ = -1;
  int uPbrPaint_ = -1, uPbrUsePaint_ = -1, uPbrAlbedoTex_ = -1, uPbrAlbedoMode_ = -1;
  int uShadMvp_ = -1;
};

}  // namespace pp
