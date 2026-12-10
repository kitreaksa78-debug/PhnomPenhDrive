// Phnom Penh Drive — Android entry point.
// NativeActivity + EGL + OpenGL ES 3. All game code is C++, no Java, no WebView.

#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "core_game.h"
#include "core_math.h"
#include "render_gl.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "PPDrive", __VA_ARGS__)

namespace {

// ------------------------------------------------------------- logging ----

char g_logPath[512] = {0};
char g_logPath2[512] = {0};

void flog(const char* fmt, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  __android_log_print(ANDROID_LOG_INFO, "PPDrive", "%s", buf);
  const char* paths[2] = {g_logPath, g_logPath2};
  for (int i = 0; i < 2; i++) {
    if (!paths[i][0]) continue;
    FILE* f = fopen(paths[i], "a");
    if (!f) continue;
    fprintf(f, "%s\n", buf);
    fclose(f);
  }
}

void logInit(android_app* app) {
  const char* in = app->activity->internalDataPath;
  const char* ext = app->activity->externalDataPath;
  if (in) snprintf(g_logPath, sizeof(g_logPath), "%s/ppdrive.log", in);
  if (ext) snprintf(g_logPath2, sizeof(g_logPath2), "%s/ppdrive.log", ext);
  if (g_logPath[0]) {
    FILE* f = fopen(g_logPath, "w");
    if (f) {
      fprintf(f, "Phnom Penh Drive boot\n");
      fclose(f);
    }
  }
  flog("boot: internal=%s external=%s", in ? in : "(null)", ext ? ext : "(null)");
}

void crashHandler(int sig) {
  char line[128];
  snprintf(line, sizeof(line), "CRASH signal=%d", sig);
  for (int i = 0; i < 2; i++) {
    const char* path = i == 0 ? g_logPath : g_logPath2;
    if (!path[0]) continue;
    FILE* f = fopen(path, "a");
    if (!f) continue;
    fprintf(f, "%s\n", line);
    fclose(f);
  }
  signal(sig, SIG_DFL);
  raise(sig);
}

void installCrashHandler() {
  signal(SIGSEGV, crashHandler);
  signal(SIGABRT, crashHandler);
  signal(SIGBUS, crashHandler);
  signal(SIGFPE, crashHandler);
  signal(SIGILL, crashHandler);
}

// ---------------------------------------------------------------- state ----

struct AppState {
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLSurface surface = EGL_NO_SURFACE;
  EGLContext context = EGL_NO_CONTEXT;
  int width = 0, height = 0;

  pp::Game game;
  pp::Renderer renderer;
  pp::HudState hud;

  bool gameReady = false;
  bool rendererReady = false;
  bool initFailed = false;
  bool firstFrameLogged = false;
  bool assetsLoaded = false;
  int frameCount = 0;
  std::vector<uint8_t> mapBytes;

  float steer = 0.0f;
  bool gas = false, brake = false;
  float moveX = 0.0f, moveZ = 0.0f;
  bool runHeld = false, jumpHeld = false, enterHeld = false;
  // One-frame requests, cleared after the next update.
  bool enterCar = false, exitCar = false, jumpPressed = false;
  double startTime = 0.0;
};

AppState g;

double nowSeconds() {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<double>(ts.tv_sec) + ts.tv_nsec / 1e9;
}

bool readAsset(android_app* app, const char* path, std::vector<uint8_t>& out) {
  AAssetManager* mgr = app->activity->assetManager;
  AAsset* asset = AAssetManager_open(mgr, path, AASSET_MODE_BUFFER);
  if (!asset) return false;
  const off_t len = AAsset_getLength(asset);
  out.resize(static_cast<size_t>(len));
  const int read = AAsset_read(asset, out.data(), static_cast<size_t>(len));
  AAsset_close(asset);
  return read == len;
}

// ----------------------------------------------------------------- egl ----

bool initEgl(android_app* app) {
  if (g.display != EGL_NO_DISPLAY) return true;
  if (!app->window) return false;
  g.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (g.display == EGL_NO_DISPLAY) {
    flog("egl: no display");
    return false;
  }
  EGLint major = 0, minor = 0;
  if (!eglInitialize(g.display, &major, &minor)) {
    flog("egl: initialize failed 0x%x", eglGetError());
    return false;
  }
  flog("egl %d.%d", major, minor);

  // Quality: ask for 4x MSAA (smooth edges), then 2x, then no MSAA.
  const EGLint depthOptions[3] = {24, 16, 0};
  const EGLint sampleOptions[3] = {4, 2, 0};
  EGLConfig config = nullptr;
  int msaaSamples = 0;
  for (int s = 0; s < 3 && !config; s++) {
    for (int i = 0; i < 3 && !config; i++) {
      const EGLint attrs[] = {
          EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
          EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
          EGL_DEPTH_SIZE, depthOptions[i],
          EGL_SAMPLE_BUFFERS, sampleOptions[s] > 0 ? 1 : 0,
          EGL_SAMPLES, sampleOptions[s],
          EGL_NONE};
      EGLint found = 0;
      EGLConfig candidate = nullptr;
      if (eglChooseConfig(g.display, attrs, &candidate, 1, &found) && found > 0 &&
          candidate) {
        EGLint depth = 0, gotSamples = 0;
        eglGetConfigAttrib(g.display, candidate, EGL_DEPTH_SIZE, &depth);
        eglGetConfigAttrib(g.display, candidate, EGL_SAMPLES, &gotSamples);
        if (depth >= depthOptions[i] && gotSamples >= sampleOptions[s]) {
          config = candidate;
          msaaSamples = gotSamples;
        }
      }
      flog("egl: depth=%d samples=%d -> %s", depthOptions[i], sampleOptions[s],
           config ? "ok" : "none");
    }
  }
  if (!config) {
    flog("egl: no ES3 window config");
    return false;
  }
  flog("egl: MSAA %d samples", msaaSamples);

  const EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  g.context = eglCreateContext(g.display, config, EGL_NO_CONTEXT, ctxAttrs);
  if (g.context == EGL_NO_CONTEXT) {
    flog("egl: no ES3 context 0x%x", eglGetError());
    return false;
  }
  EGLint visualId = 0;
  eglGetConfigAttrib(g.display, config, EGL_NATIVE_VISUAL_ID, &visualId);
  ANativeWindow_setBuffersGeometry(app->window, 0, 0, visualId);
  g.surface = eglCreateWindowSurface(g.display, config, app->window, nullptr);
  if (g.surface == EGL_NO_SURFACE) {
    flog("egl: no window surface 0x%x", eglGetError());
    return false;
  }
  if (!eglMakeCurrent(g.display, g.surface, g.surface, g.context)) {
    flog("egl: makeCurrent failed 0x%x", eglGetError());
    return false;
  }
  eglQuerySurface(g.display, g.surface, EGL_WIDTH, &g.width);
  eglQuerySurface(g.display, g.surface, EGL_HEIGHT, &g.height);
  flog("egl: surface %dx%d", g.width, g.height);

  const GLubyte* version = glGetString(GL_VERSION);
  const GLubyte* renderer = glGetString(GL_RENDERER);
  flog("gl: %s / %s", version ? reinterpret_cast<const char*>(version) : "?",
       renderer ? reinterpret_cast<const char*>(renderer) : "?");

  g.renderer.resize(g.width, g.height);
  return true;
}

void termEgl() {
  if (g.display != EGL_NO_DISPLAY) {
    g.renderer.shutdown();
    g.rendererReady = false;
    eglMakeCurrent(g.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g.context != EGL_NO_CONTEXT) eglDestroyContext(g.display, g.context);
    if (g.surface != EGL_NO_SURFACE) eglDestroySurface(g.display, g.surface);
    eglTerminate(g.display);
  }
  g.display = EGL_NO_DISPLAY;
  g.surface = EGL_NO_SURFACE;
  g.context = EGL_NO_CONTEXT;
}

// --------------------------------------------------------------- startup ----

void firstFrameInit(android_app* app) {
  if (!g.assetsLoaded) {
    if (!readAsset(app, "map.ppmap", g.mapBytes)) {
      flog("ERROR: cannot read assets/map.ppmap");
      g.initFailed = true;
      return;
    }
    flog("map.ppmap loaded: %zu bytes", g.mapBytes.size());
    g.assetsLoaded = true;
  }

  if (!g.gameReady) {
    if (!g.game.init(g.mapBytes.data(), g.mapBytes.size())) {
      flog("ERROR: map rejected: %s", g.game.map.lastError());
      g.initFailed = true;
      return;
    }
    g.gameReady = true;
    flog("map ready: %zu roads, %zu buildings, spawn %.1f,%.1f heading %.2f",
         g.game.map.roads.size(), g.game.map.buildings.size(), g.game.px,
         g.game.pz, g.game.heading);
  }

  if (!g.rendererReady) {
    const pp::AssetLoader loader = [app](const char* path, std::vector<uint8_t>& out) {
      return readAsset(app, path, out);
    };
    if (!g.renderer.init(loader)) {
      flog("ERROR: renderer init failed: %s", g.renderer.lastError());
      g.initFailed = true;
      return;
    }
    g.renderer.resize(g.width, g.height);
    g.rendererReady = true;
    flog("renderer ready");
  }
  g.startTime = nowSeconds();
}

// --------------------------------------------------------------- input ----

int32_t handleInput(android_app* app, AInputEvent* event) {
  if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
    return 0;
  }
  const int32_t action = AMotionEvent_getAction(event);
  const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
  const int32_t index =
      (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
  const int32_t count = AMotionEvent_getPointerCount(event);
  const float w = static_cast<float>(g.width);
  const float h = static_cast<float>(g.height);
  if (w <= 0 || h <= 0) return 1;

  // The minimap sits top left (see Renderer::buildHud). A tap on it opens the
  // whole city map; any tap while the map is open closes it again.
  {
    const float mmPx = std::min(w, h) * 0.30f;
    const float mmX0 = 0.045f * w, mmY0 = 0.055f * h;
    if (masked == AMOTION_EVENT_ACTION_DOWN && count > 0) {
      const float tx = AMotionEvent_getX(event, 0), ty = AMotionEvent_getY(event, 0);
      const bool onMap = tx >= mmX0 - 12.0f && tx <= mmX0 + mmPx + 12.0f &&
                         ty >= mmY0 - 12.0f && ty <= mmY0 + mmPx + 12.0f;
      if (onMap) {
        g.hud.fullMap = true;
      } else if (g.hud.fullMap) {
        g.hud.fullMap = false;
      }
    }
    if (g.hud.fullMap) {
      g.steer = 0.0f;
      g.gas = false;
      g.brake = false;
      return 1;
    }
  }

  // Touch helpers: the HUD is drawn in units of screen height, so a button at
  // (bx, by) sits here in pixels.
  const float axH = w / h;
  auto hudX = [&](float hx) { return w * 0.5f + hx * (h * 0.5f); };
  auto hudY = [&](float hy) { return h * 0.5f - hy * (h * 0.5f); };
  struct Btn {
    float x, y, r;
  };
  Btn btns[3];
  int nbtn = 0;
  const bool onFoot = g.game.onFoot;
  if (onFoot) {
    btns[nbtn++] = {hudX(axH - 0.30f), hudY(-0.12f), 0.14f * h * 0.5f};   // enter car
    btns[nbtn++] = {hudX(axH - 0.30f), hudY(-0.52f), 0.13f * h * 0.5f};   // jump
    btns[nbtn++] = {hudX(axH - 0.66f), hudY(-0.70f), 0.13f * h * 0.5f};   // run
  } else {
    btns[nbtn++] = {hudX(axH - 0.30f), hudY(-0.16f), 0.115f * h * 0.5f};  // exit car
  }
  auto hitButton = [&](float x, float y) {
    for (int b = 0; b < nbtn; b++) {
      const float dx = x - btns[b].x, dy = y - btns[b].y;
      if (dx * dx + dy * dy <= btns[b].r * btns[b].r * 1.25f) return b;
    }
    return -1;
  };

  float steer = 0.0f, moveX = 0.0f, moveZ = 0.0f;
  bool gas = false, brake = false, run = false, enter = false, jump = false;
  for (int32_t i = 0; i < count; i++) {
    if (masked == AMOTION_EVENT_ACTION_POINTER_UP && i == index) continue;
    const float x = AMotionEvent_getX(event, i);
    const float y = AMotionEvent_getY(event, i);
    const int b = hitButton(x, y);
    if (b >= 0) {
      if (b == 0) {
        // Car button: get in on foot, get out while driving.
        if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
          g.enterCar = true;
          g.exitCar = true;
        }
        g.enterHeld = true;
      } else if (b == 1) {
        if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
          g.jumpPressed = true;
        }
        g.jumpHeld = true;
      } else if (b == 2) {
        run = true;
        g.runHeld = true;
      }
      continue;
    }
    if (onFoot) {
      // Left half of the screen is the walk stick.
      if (x < w * 0.55f) {
        moveX = pp::clampf((x - w * 0.20f) / (w * 0.16f), -1.0f, 1.0f);
        moveZ = pp::clampf((h * 0.47f - y) / (h * 0.20f), -1.0f, 1.0f);
      }
    } else if (x < w * 0.45f) {
      steer = pp::clampf((x - w * 0.20f) / (w * 0.18f), -1.0f, 1.0f);
    } else if (x > w * 0.55f) {
      if (y > h * 0.55f) gas = true;
      else brake = true;
    }
  }
  if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_CANCEL) {
    steer = 0.0f;
    gas = false;
    brake = false;
    run = false;
    moveX = 0.0f;
    moveZ = 0.0f;
    g.enterHeld = false;
    g.jumpHeld = false;
    g.runHeld = false;
  }
  g.steer = steer;
  g.gas = gas;
  g.brake = brake;
  g.moveX = moveX;
  g.moveZ = moveZ;
  g.runHeld = run;
  return 1;
}

}  // namespace

void android_main(android_app* app) {
  app->onAppCmd = [](android_app* a, int32_t cmd) {
    switch (cmd) {
      case APP_CMD_INIT_WINDOW:
        flog("cmd: INIT_WINDOW");
        if (a->window && initEgl(a)) firstFrameInit(a);
        break;
      case APP_CMD_TERM_WINDOW:
        flog("cmd: TERM_WINDOW");
        termEgl();
        break;
      case APP_CMD_WINDOW_RESIZED:
        if (g.display != EGL_NO_DISPLAY && g.surface != EGL_NO_SURFACE) {
          eglQuerySurface(g.display, g.surface, EGL_WIDTH, &g.width);
          eglQuerySurface(g.display, g.surface, EGL_HEIGHT, &g.height);
          g.renderer.resize(g.width, g.height);
        }
        break;
      case APP_CMD_LOST_FOCUS:
        g.gas = g.brake = false;
        g.steer = 0.0f;
        break;
      default:
        break;
    }
  };
  app->onInputEvent = handleInput;

  logInit(app);
  installCrashHandler();
  flog("android_main started (%s %s)", __DATE__, __TIME__);

  double last = nowSeconds();
  while (!app->destroyRequested) {
    // Wait up to 8 ms for the first event, then drain what is queued.
    // ALooper_pollOnce replaces the removed ALooper_pollAll (newer NDKs).
    for (int waited = 0; !app->destroyRequested; waited++) {
      int events = 0;
      android_poll_source* source = nullptr;
      const int r = ALooper_pollOnce(waited == 0 ? 8 : 0, nullptr, &events,
                                     reinterpret_cast<void**>(&source));
      if (r == ALOOPER_POLL_TIMEOUT || r == ALOOPER_POLL_ERROR) break;
      if (source) source->process(app, source);
    }
    if (g.display == EGL_NO_DISPLAY || g.surface == EGL_NO_SURFACE) continue;
    if (!g.gameReady || !g.rendererReady) {
      firstFrameInit(app);
      if (!g.gameReady || !g.rendererReady || g.initFailed) continue;
    }

    const double now = nowSeconds();
    float dt = static_cast<float>(now - last);
    last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.0f) dt = 0.0f;

    // Nothing moves while the whole city map is open.
    const bool mapOpen = g.hud.fullMap;
    pp::InputState in;
    in.steer = mapOpen ? 0.0f : g.steer;
    in.throttle = (!mapOpen && g.gas) ? 1.0f : 0.0f;
    in.brake = (!mapOpen && g.brake) ? 1.0f : 0.0f;
    in.moveX = mapOpen ? 0.0f : g.moveX;
    in.moveZ = mapOpen ? 0.0f : g.moveZ;
    in.run = !mapOpen && g.runHeld;
    in.jump = !mapOpen && g.jumpPressed;
    in.enterCar = !mapOpen && g.game.onFoot && g.enterCar;
    in.exitCar = !mapOpen && !g.game.onFoot && g.exitCar;
    g.game.update(dt, in);
    g.enterCar = false;
    g.exitCar = false;
    g.jumpPressed = false;

    g.hud.steer = g.game.steerSmooth;
    g.hud.throttle = in.throttle;
    g.hud.brake = in.brake;
    g.hud.gasHeld = g.gas;
    g.hud.brakeHeld = g.brake;
    g.hud.onFoot = g.game.onFoot;
    g.hud.swimming = g.game.swimming;
    g.hud.nearCar = g.game.onFoot && g.game.nearestCarDistance() < 14.0f;
    g.hud.moveX = g.moveX;
    g.hud.moveZ = g.moveZ;
    g.hud.enterHeld = g.enterHeld;
    g.hud.jumpHeld = g.jumpHeld;
    g.hud.runHeld = g.runHeld;

    g.renderer.draw(g.game, g.hud, static_cast<float>(now - g.startTime));
    if (g.frameCount < 3) {
      const GLenum glErr = glGetError();
      if (glErr != GL_NO_ERROR) flog("gl error 0x%x on frame %d", glErr, g.frameCount);
    }
    if (!eglSwapBuffers(g.display, g.surface)) {
      flog("eglSwapBuffers failed 0x%x", eglGetError());
    }
    if (!g.firstFrameLogged) {
      g.firstFrameLogged = true;
      flog("first frame: %dx%d, %d chunks, %d buildings drawn",
           g.width, g.height, g.renderer.lastDrawnChunks(),
           g.renderer.lastDrawnBuildings());
    }
    g.frameCount++;
  }
  termEgl();
}
