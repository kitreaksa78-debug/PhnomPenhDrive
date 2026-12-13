// OpenGL ES 3 renderer for Phnom Penh Drive.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core_game.h"
#include "core_math.h"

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
  bool fullMap = false;          // true: the whole city map covers the screen
  // On foot: walk stick on the left, ENTER CAR / JUMP / RUN on the right.
  bool onFoot = false;
  bool swimming = false;
  // Title / login screen: the world is ready behind it, one tap starts play.
  bool title = false;
  float titleTime = 0.0f;
  bool loading = false;
  bool nearCar = false;
  bool enterHeld = false;
  bool jumpHeld = false;
  bool runHeld = false;
  bool punchHeld = false;
  float health = 1.0f;   // 0..1, GTA-style bar, top right
  float armor = 1.0f;    // 0..1, drawn under the health bar
  float moveX = 0.0f, moveZ = 0.0f;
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
  int lastDrawnActors() const { return drawnActors_; }
  int lastActorDraws() const { return drawnGroups_; }
  float aspect() const { return height_ > 0 ? static_cast<float>(width_) / height_ : 1.0f; }

 private:
  struct Chunk {
    unsigned int vbo = 0;
    int vertices = 0;
    int buildings = 0;
    float x = 0, z = 0;
    uint32_t lastSeen = 0;
  };

  struct VisibleChunk {
    unsigned int vbo = 0;
    int vertices = 0;
  };

  struct ActorMesh {
    unsigned int vbo = 0;
    int verts = 0;
  };

  // One instance of a procedural model: transform, palette and animation.
  struct ActorInstance {
    int mesh = 0;
    float m[16];
    float col0[4];
    float col1[4];
    float col2[4];
    float col3[4];
    float anim[2];
  };

  bool loadTexture(const std::vector<uint8_t>& bytes, unsigned int* tex);
  bool initShadowMap();
  bool buildStaticGeometry(const Game& game);
  bool buildChunk(const MapData& map, int cx, int cz, Chunk* out);
  void collectChunks(const Game& game);
  void drawVisibleChunks(bool withUv);
  bool buildActorMeshes();
  void buildActorInstances(const Game& game);
  void drawActorInstances(const M4& vp, bool shadowPass, const V3& eye, const V3& sunN,
                          const V3& fogColor, float day, float night,
                          float shadowStrength, const M4& lightVp, float sunI);
  void buildTreeList(const MapData& map);
  void buildTreeVertices(const Game& game);
  void buildLampVertices(const Game& game);
  bool loadImportedModels(const AssetLoader& loader);
  // Chooses which OSM buildings get a CC0 GLB model instead of the procedural
  // box (see tools/fetch_cc0_glb.py and tools/build_glb_pack.py).
  void planCityModels(const MapData& map);
  // Parked cars and motorbikes along the road edges (models/city/cars.txt).
  void planParkedVehicles(const MapData& map);
  // Trees, street props and boats along the roads and the river.
  void planStreetFurniture(const MapData& map);
  // Phnom Penh landmarks (Wat Phnom, Royal Palace, Central Market...) placed
  // at their real OpenStreetMap coordinates with the closest CC0 mesh.
  void planLandmarks(const MapData& map);
  // Streamed CC0 meshes: a building, tree or prop uploads when the camera
  // comes close and gives its buffers back when it leaves.
  bool ensureModel(int index);
  void releaseModel(int index);
  void updateModelResidency();
  void buildImportedInstances(const Game& game);
  void drawImported(const M4& vp, const V3& eye, const V3& sunN, const V3& fogColor,
                    float day, float night, float sunI);
  void drawImportedShadow(const M4& lightVp);
  // Instanced CC0 building pass: one draw call per model, many instances.
  void buildCityDraws(const Game& game);
  void drawCity(const M4& vp, const V3& eye, const V3& sunN, const V3& fogColor,
                float day, float night, float sunI, bool depthOnly);
  void makeExplosionTexture();
  void updateExplosions(const Game& game, float timeSeconds);
  void drawExplosions(const M4& vp, const V3& eye, float timeSeconds);
  void buildShadowVertices(const Game& game);
  void drawFullMap(const Game& game);
  void buildHud(const Game& game, const HudState& hud);

  const char* error_ = "";
  int width_ = 0, height_ = 0;

  unsigned int texProg_ = 0, groundProg_ = 0, waterProg_ = 0, hudProg_ = 0, skyProg_ = 0;
  unsigned int glowProg_ = 0, carProg_ = 0, cityProg_ = 0;
  unsigned int cityInstVbo_ = 0;
  std::vector<float> cityInstData_;
  struct CityDraw { int model = 0; int first = 0; int count = 0; };
  std::vector<CityDraw> cityDraws_;
  int uCityVp_ = -1, uCityAlb_ = -1, uCityOrm_ = -1, uCityNrm_ = -1, uCityCam_ = -1,
      uCitySun_ = -1, uCitySunI_ = -1, uCityFog_ = -1, uCityFogColor_ = -1,
      uCityDay_ = -1, uCityNight_ = -1, uCityDepth_ = -1;
  unsigned int pbrProg_ = 0, actorShadowProg_ = 0;
  unsigned int facadeTex_ = 0, treeTex_ = 0, palmTex_ = 0;
  unsigned int pbrAlb_ = 0, pbrNrm_ = 0, pbrOrm_ = 0;
  unsigned int roadVbo_ = 0, waterVbo_ = 0, groundVbo_ = 0, fullVbo_ = 0;
  unsigned int hudVbo_ = 0, minimapVbo_ = 0, treeVbo_ = 0, shadowVbo_ = 0, glowVbo_ = 0;
  unsigned int instVbo_ = 0;
  int roadVerts_ = 0, waterVerts_ = 0, minimapVerts_ = 0;

  // Sun shadow map: one depth texture, rendered from the light each frame.
  unsigned int shadowProg_ = 0, shadowFbo_ = 0, shadowTex_ = 0;
  int shadowSize_ = 2048;
  bool shadowOk_ = false;
  int maxAniso_ = 1;
  float fps_ = 0.0f;
  double lastDrawTime_ = -1.0;
  std::vector<VisibleChunk> visible_;   // chunks inside the view, drawn twice per frame

  // Procedural 3D actor meshes: 100 vehicles, 100 people, 2 airliners.
  std::vector<ActorMesh> meshes_;
  std::vector<ActorInstance> instances_;
  std::vector<ActorInstance> ordered_;
  std::vector<int> groupStart_;
  std::vector<int> groupCount_;
  std::vector<float> instData_;
  int drawnActors_ = 0, drawnGroups_ = 0;

  std::unordered_map<uint64_t, Chunk> chunks_;  // keyed by map grid cell
  uint32_t frame_ = 0;
  int drawnChunks_ = 0, drawnBuildings_ = 0;

  // scratch buffers reused every frame
  std::vector<float> hudVerts_;
  std::vector<float> treeVerts_;
  std::vector<float> palmVerts_;
  std::vector<float> lampVerts_;
  std::vector<float> postVerts_;

  // Car models imported from mint.gg (CC0 GLB, converted offline).
  struct ImportedModel {
    std::string name;
    unsigned int vbo = 0, ibo = 0;
    int indexCount = 0;
    unsigned int alb = 0, orm = 0, nrm = 0;
    float length = 4.5f;      // metres, target size in the game
    float meshLength = 1.9f;  // metres, length of the raw GLB mesh
    float meshMinY = 0.0f;    // lowest point of the raw mesh (wheels)
    bool isBuilding = false;  // true for imported building meshes
    int kind = -1;            // CityKind for buildings, -1 for cars
    float meshHeight = 1.0f;  // raw mesh height, metres
    float meshSpanX = 1.0f, meshSpanZ = 1.0f;   // raw mesh footprint
    float targetH = 0.0f;     // real height in metres for street props, 0 = auto
    bool resident = false;    // GL buffers and textures are uploaded
    int lastUse = 0;          // frame number of the last draw
    // Wheels split out of the mesh so they can spin about their own axle.
    unsigned int wibo = 0, wvbo = 0;
    int wheelIndexCount = 0;
    int wheelCount = 0;
    float wheelR = 0.0f;          // raw mesh radius of a wheel
    float wheelC[4][3];
  };

  // Simple particle explosion (fire + smoke billboard).
  struct Explosion {
    float x = 0, y = 0, z = 0;
    float start = 0.0f;   // timeSeconds when it started
    float scale = 1.0f;
  };
  std::vector<ImportedModel> imported_;
  bool playerImported_ = false;
  struct ImportedInst {
    int model = 0;
    float x = 0, y = 0, z = 0, heading = 0, scale = 1.0f;
    bool shadow = true;   // buildings far away skip the sun shadow pass
  };
  std::vector<ImportedInst> importedInst_;
  std::vector<uint8_t> trafficImported_;   // 1 = drawn by the imported mesh path
  // Indices into imported_ that are real cars and motorbikes (not buildings).
  std::vector<int> carModels_;
  // Trees and street props streamed from the CC0 catalogue.
  std::vector<int> furnitureModels_;
  std::vector<int> resident_;
  std::vector<uint8_t> wanted_;
  AssetLoader loader_;
  std::vector<ImportedInst> propInst_;
  std::unordered_map<uint64_t, std::vector<int>> propCells_;
  std::vector<ImportedInst> landmarkInst_;
  // Parked vehicles planned once from the road network. The 200 m cell index
  // keeps the per-frame scan to the few cells around the camera.
  std::vector<ImportedInst> parkedInst_;
  std::unordered_map<uint64_t, std::vector<int>> parkedCells_;
  // Buildings that draw a CC0 GLB mesh, and the buildings they replace.
  struct CityPlan {
    int model = 0;
    int building = 0;
    float x = 0, z = 0, heading = 0, scale = 1.0f;
  };
  struct CityCand {
    float d2 = 0;
    int idx = 0;
  };
  std::vector<CityPlan> cityPlans_;
  std::vector<uint8_t> replacedBuilding_;
  std::vector<CityCand> cityCand_;
  // Explosion particles (fire/smoke) triggered in the world.
  std::vector<Explosion> explosions_;
  unsigned int expTex_ = 0;
  bool explodedOnce_ = false;
  float prevSpeed_ = 0.0f;
  std::vector<float> shadowVerts_;
  struct TreeInst { float x, z, h; bool palm; };
  std::vector<TreeInst> trees_;
  bool treesBuilt_ = false;
  std::vector<uint8_t> roadMask_;
  float maskX_ = 0.0f, maskZ_ = 0.0f;
  int maskNX_ = 0, maskNZ_ = 0;
  // Sentinel-2 vegetation grid (tools/fetch_sentinel.py), one byte per cell.
  // Empty when assets/veg.bin is missing: only road-side trees are drawn then.
  std::vector<uint8_t> veg_;
  float vegX0_ = 0.0f, vegZ0_ = 0.0f, vegCell_ = 20.0f;
  int vegNX_ = 0, vegNZ_ = 0;
  bool vegLoaded_ = false;

  // uniforms (locations cached at init)
  int uTexMvp_ = -1, uTexTex_ = -1, uTexCam_ = -1, uTexFog_ = -1, uTexFogColor_ = -1,
      uTexAlpha_ = -1, uTexDay_ = -1, uTexNight_ = -1;
  int uTexShadowMap_ = -1, uTexShadowMvp_ = -1, uTexShadowTexel_ = -1,
      uTexShadowStrength_ = -1;
  int uGroundSun_ = -1, uGroundShadowMap_ = -1, uGroundShadowMvp_ = -1,
      uGroundShadowTexel_ = -1, uGroundShadowStrength_ = -1;
  int uShadowMvp_ = -1;
  int uGroundMvp_ = -1, uGroundCam_ = -1, uGroundFog_ = -1, uGroundFogColor_ = -1;
  int uGroundNight_ = -1, uGroundSky_ = -1;
  int uGlowMvp_ = -1, uGlowCam_ = -1, uGlowFog_ = -1;
  int uCarVp_ = -1, uCarModel_ = -1, uCarAlb_ = -1, uCarOrm_ = -1, uCarNrm_ = -1,
      uCarCam_ = -1, uCarSun_ = -1, uCarSunI_ = -1, uCarFog_ = -1, uCarFogColor_ = -1,
      uCarDay_ = -1, uCarNight_ = -1;
  int uCarWheelC_ = -1, uCarWheelR_ = -1, uCarWheelA_ = -1;
  int uWaterMvp_ = -1, uWaterCam_ = -1, uWaterTime_ = -1, uWaterFog_ = -1, uWaterFogColor_ = -1;
  int uHudMvp_ = -1;
  int uHudClip_ = -1;    // circular clip for the round minimap
  int playerMesh_ = -1;  // index of the player's own body mesh
  int uSkySun_ = -1, uSkyAspect_ = -1, uSkyNight_ = -1;

  // PBR program uniforms.
  int uPbrVp_ = -1, uPbrCam_ = -1, uPbrSun_ = -1, uPbrSunI_ = -1, uPbrFog_ = -1,
      uPbrFogColor_ = -1, uPbrDay_ = -1, uPbrSky_ = -1, uPbrGround_ = -1,
      uPbrNight_ = -1, uPbrShadowMap_ = -1, uPbrShadowMvp_ = -1, uPbrShadowTexel_ = -1,
      uPbrShadowStrength_ = -1, uPbrAlb_ = -1, uPbrNrm_ = -1, uPbrOrm_ = -1;
  int uActorShadowVp_ = -1;
};

}  // namespace pp
