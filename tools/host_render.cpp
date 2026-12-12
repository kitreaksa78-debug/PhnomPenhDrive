// Off-screen renderer harness: runs the real render_gl.cpp against Mesa
// (llvmpipe) on the host so the game can be looked at without a phone.
//
//   g++ -std=c++17 -O2 -I$NDK/.../sysroot/usr/include \
//       app/src/main/cpp/core_map.cpp app/src/main/cpp/core_game.cpp \
//       app/src/main/cpp/render_gl.cpp tools/host_render.cpp \
//       -L/tmp/mesa/usr/lib/x86_64-linux-gnu -l:libEGL_mesa.so.0 \
//       -l:libGLESv2.so.2 -ldl -lpthread -lm -o /tmp/host_render

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../app/src/main/cpp/core_game.h"
#include "../app/src/main/cpp/landmarks.h"
#include "../app/src/main/cpp/core_math.h"
#include "../app/src/main/cpp/render_gl.h"

namespace {

bool readFile(const std::string& path, std::vector<uint8_t>* out) {
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  const long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  out->resize(static_cast<size_t>(n));
  const bool ok = fread(out->data(), 1, out->size(), f) == out->size();
  fclose(f);
  return ok;
}

const int WIDTH = 1280;
const int HEIGHT = 720;

}  // namespace

int main(int argc, char** argv) {
  const std::string assets = argc > 1 ? argv[1] : "app/src/main/assets";
  const std::string outPath = argc > 2 ? argv[2] : "/tmp/game.ppm";
  const int warmupFrames = argc > 3 ? atoi(argv[3]) : 90;
  // startHourV is applied after game.init()


  // ---- EGL surfaceless context ----
  EGLDisplay display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,
                                             EGL_DEFAULT_DISPLAY, nullptr);
  if (display == EGL_NO_DISPLAY) {
    fprintf(stderr, "no EGL display\n");
    return 2;
  }
  EGLint major = 0, minor = 0;
  if (!eglInitialize(display, &major, &minor)) {
    fprintf(stderr, "eglInitialize failed 0x%x\n", eglGetError());
    return 2;
  }
  printf("EGL %d.%d\n", major, minor);
  eglBindAPI(EGL_OPENGL_ES_API);

  const EGLint cfgAttrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                             EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                             EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                             EGL_DEPTH_SIZE, 24, EGL_NONE};
  EGLConfig config = nullptr;
  EGLint count = 0;
  if (!eglChooseConfig(display, cfgAttrs, &config, 1, &count) || count < 1) {
    fprintf(stderr, "no EGL config\n");
    return 2;
  }
  const EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLContext ctx = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttrs);
  if (ctx == EGL_NO_CONTEXT) {
    fprintf(stderr, "no ES3 context 0x%x\n", eglGetError());
    return 2;
  }
  if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
    fprintf(stderr, "makeCurrent failed 0x%x\n", eglGetError());
    return 2;
  }
  printf("GL: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

  // ---- offscreen target ----
  GLuint fbo = 0, colorTex = 0, depthRb = 0;
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glGenTextures(1, &colorTex);
  glBindTexture(GL_TEXTURE_2D, colorTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, WIDTH, HEIGHT, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
  glGenRenderbuffers(1, &depthRb);
  glBindRenderbuffer(GL_RENDERBUFFER, depthRb);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, WIDTH, HEIGHT);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fprintf(stderr, "framebuffer incomplete\n");
    return 2;
  }

  // ---- game + renderer ----
  std::vector<uint8_t> mapBytes;
  if (!readFile(assets + "/map.ppmap", &mapBytes)) {
    fprintf(stderr, "cannot read map.ppmap\n");
    return 2;
  }
  static pp::Game game;
  const bool startHour = argc > 4;
  const float startHourV = startHour ? static_cast<float>(atof(argv[4])) : 16.4f;
  if (!game.init(mapBytes.data(), mapBytes.size())) {
    fprintf(stderr, "map rejected: %s\n", game.map.lastError());
    return 2;
  }
  printf("map: %zu roads, %zu buildings at %.1f,%.1f heading %.2f\n",
         game.map.roads.size(), game.map.buildings.size(), game.px, game.pz,
         game.heading);

  // Optional: teleport to a real latitude/longitude, e.g. the Royal Palace,
  // so a landmark can be looked at without a phone.
  //   host_render <assets> <out.ppm> <frames> <hour> <lat> <lon> <headingDeg> [camAlt]
  if (argc > 7) {
    const double lat = atof(argv[5]);
    const double lon = atof(argv[6]);
    float wantHeading = static_cast<float>(atof(argv[7]) * 3.14159265358979 / 180.0);
    float wx = 0, wz = 0;
    game.worldFromLatLon(lat, lon, &wx, &wz);
    float rx = wx, rz = wz, rh = wantHeading;
    const bool onRoad = game.map.nearestRoadPoint(wx, wz, 300.0f, &rx, &rz, &rh);
    // PP_EXACT=1 keeps the exact coordinate (used to stand in the river).
    if (onRoad && !getenv("PP_EXACT")) { wx = rx; wz = rz; }
    game.resetPlayer(wx, wz, wantHeading);
    game.respawnActors();
    printf("landmark lat %.5f lon %.5f -> %.1f,%.1f (road %s, %.1f m away)\n", lat, lon,
           wx, wz, onRoad ? "found" : "missing",
           std::sqrt((rx - wx) * (rx - wx) + (rz - wz) * (rz - wz)));
  }

  static pp::Renderer renderer;
  const pp::AssetLoader loader = [&assets](const char* path, std::vector<uint8_t>& out) {
    return readFile(assets + "/" + path, &out);
  };
  game.timeOfDay = startHourV;
  if (!renderer.init(loader)) {
    fprintf(stderr, "renderer init failed: %s\n", renderer.lastError());
    return 2;
  }
  renderer.resize(WIDTH, HEIGHT);

  pp::HudState hud;
  pp::InputState in;
  in.throttle = 0.85f;
  for (int i = 0; i < warmupFrames; i++) {
    in.steer = std::sin(i * 0.02f) * 0.35f;
    game.update(1.0f / 60.0f, in);
    hud.steer = game.steerSmooth;
    hud.throttle = in.throttle;
    hud.gasHeld = true;
    renderer.draw(game, hud, 6.0f + i / 60.0f);
  }
  {
    float best = 1e9f;
    for (const auto& t : game.traffic) {
      const float dx = t.x - game.px, dz = t.z - game.pz;
      best = std::min(best, std::sqrt(dx * dx + dz * dz));
    }
    printf("closest traffic %.1f m\n", best);
  }
  {
    int near = 0, close10 = 0;
    for (const auto& p : game.peds) {
      const float dx = p.x - game.px, dz = p.z - game.pz;
      if (dx * dx + dz * dz < 120.0f * 120.0f) near++;
      if (dx * dx + dz * dz < 20.0f * 20.0f) close10++;
    }
    printf("peds: %zu total, %d within 120 m, %d within 20 m\n", game.peds.size(), near,
           close10);
  }
  printf("actors: %d instances in %d instanced draws\n", renderer.lastDrawnActors(),
         renderer.lastActorDraws());
  printf("drawn: %d chunks, %d buildings, speed %.0f km/h at %.1f,%.1f\n",
         renderer.lastDrawnChunks(), renderer.lastDrawnBuildings(), game.speedKmh(),
         game.px, game.pz);

  // Optional high camera, to look at a whole landmark from above.
  if (argc > 8) {
    const float alt = static_cast<float>(atof(argv[8]));
    if (alt > 1.0f) {
      const float back = alt * 0.8f + 12.0f;
      game.camY = alt;
      game.camX = game.px - std::sin(game.camYaw) * back;
      game.camZ = game.pz - std::cos(game.camYaw) * back;
      renderer.draw(game, hud, 12.0f);
      printf("camera alt %.0f m, back %.0f m\n", alt, back);
    }
  }

  // PP_FULLMAP=1 opens the whole-city map, like a tap on the minimap.
  if (getenv("PP_FULLMAP")) {
    hud.fullMap = true;
    renderer.draw(game, hud, 20.0f);
    hud.fullMap = false;
    printf("full map drawn\n");
  }

  // PP_TITLE=1 draws the login / title screen on top of the city.
  if (getenv("PP_TITLE")) {
    hud.title = true;
    hud.titleTime = 2.4f;
    renderer.draw(game, hud, 30.0f);
    hud.title = false;
    printf("title screen drawn\n");
  }

  const GLenum err = glGetError();
  if (err != GL_NO_ERROR) printf("GL ERROR 0x%x\n", err);

  std::vector<uint8_t> pixels(static_cast<size_t>(WIDTH) * HEIGHT * 4);
  // PP_ONFOOT=1: step out of the car, walk and draw the on-foot HUD.
  if (getenv("PP_ONFOOT")) {
    in.throttle = 0.0f;
    in.steer = 0.0f;
    in.exitCar = true;
    game.update(1.0f / 60.0f, in);
    in.exitCar = false;
    in.moveX = 0.25f;
    in.moveZ = 1.0f;
    in.run = true;
    for (int i = 0; i < 80; i++) {
      game.update(1.0f / 60.0f, in);
      hud.onFoot = game.onFoot;
      hud.swimming = game.swimming;
      hud.moveX = in.moveX;
      hud.moveZ = in.moveZ;
      hud.runHeld = true;
      hud.gasHeld = false;
      renderer.draw(game, hud, 9.0f + i / 60.0f);
    }
    printf("on foot: %d swim %d at %.1f,%.1f (car %.1f,%.1f) peds %zu traffic %zu\n",
           game.onFoot ? 1 : 0, game.swimming ? 1 : 0, game.px, game.pz, game.carX,
           game.carZ, game.peds.size(), game.traffic.size());
  }

  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

  // The GL origin is bottom-left; flip while writing so the PNG is upright.
  FILE* out = fopen(outPath.c_str(), "wb");
  if (!out) {
    fprintf(stderr, "cannot write %s\n", outPath.c_str());
    return 2;
  }
  fprintf(out, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
  for (int y = HEIGHT - 1; y >= 0; y--) {
    for (int x = 0; x < WIDTH; x++) {
      const uint8_t* p = &pixels[(static_cast<size_t>(y) * WIDTH + x) * 4];
      fputc(p[0], out);
      fputc(p[1], out);
      fputc(p[2], out);
    }
  }
  fclose(out);
  printf("wrote %s\n", outPath.c_str());

  // Report a few pixels so a black frame is obvious in the log.
  auto at = [&](int x, int y) {
    const uint8_t* p = &pixels[(static_cast<size_t>(y) * WIDTH + x) * 4];
    return p[0] + p[1] + p[2];
  };
  printf("pixel sums: sky=%d road=%d corner=%d\n", at(640, 650), at(640, 120), at(5, 5));

  // PP_TOUR=1: stop at every real place in landmarks.h in turn and write one
  // frame per place (out_00.ppm, out_01.ppm ...). This is how the whole city is
  // looked at from one area to the next without a phone.
  if (getenv("PP_TOUR")) {
    std::string base = outPath;
    const size_t dot = base.rfind('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    in.throttle = 0.0f;
    in.steer = 0.0f;
    hud.onFoot = false;
    for (int li = 0; li < pp::kLandmarkCount; li++) {
      const pp::LandmarkDef& d = pp::kLandmarks[li];
      float wx = 0.0f, wz = 0.0f;
      game.worldFromLatLon(d.lat, d.lon, &wx, &wz);
      // Stand on the exact plot, so the whole site is in front of the camera.
      game.resetPlayer(wx, wz, d.heading);
      game.respawnActors();
      const float alt = std::min(140.0f, std::max(24.0f, d.height * 0.6f + 18.0f));
      const float back = alt * 1.6f + 30.0f;   // whole site in the frame
      game.camY = alt;
      game.camX = game.px - std::sin(game.camYaw) * back;
      game.camZ = game.pz - std::cos(game.camYaw) * back;
      for (int f = 0; f < 14; f++) renderer.draw(game, hud, 40.0f + li * 2.0f + f / 60.0f);
      glBindFramebuffer(GL_FRAMEBUFFER, fbo);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
      char path[512];
      std::snprintf(path, sizeof(path), "%s_%02d.ppm", base.c_str(), li);
      FILE* f = fopen(path, "wb");
      if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        continue;
      }
      fprintf(f, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
      for (int y = HEIGHT - 1; y >= 0; y--) {
        for (int x = 0; x < WIDTH; x++) {
          const uint8_t* p = &pixels[(static_cast<size_t>(y) * WIDTH + x) * 4];
          fputc(p[0], f);
          fputc(p[1], f);
          fputc(p[2], f);
        }
      }
      fclose(f);
      printf("tour %02d %-24s at %.0f,%.0f alt %.0f -> %s\n", li, d.label, wx, wz, alt,
             path);
    }
  }
  return 0;
}
