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
#include "hud_layout.h"
#include "landmarks.h"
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
  bool started = false;   // false: the title / login screen is showing
  bool initFailed = false;
  bool firstFrameLogged = false;
  bool assetsLoaded = false;
  int frameCount = 0;
  std::vector<uint8_t> mapBytes;

  float steer = 0.0f;
  bool gas = false, brake = false;
  float moveX = 0.0f, moveZ = 0.0f;
  bool runHeld = false, jumpHeld = false, enterHeld = false, punchHeld = false;
  // Camera drag and pinch, collected per frame.
  float lookX = 0.0f, lookY = 0.0f, zoom = 0.0f;
  // One-frame requests, cleared after the next update.
  bool enterCar = false, exitCar = false, jumpPressed = false, punchPressed = false;
  // PLACE button: jump the car to the next real Phnom Penh site.
  bool tourNext = false;
  int tourIndex = -1;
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

// Touch bookkeeping: every finger keeps a role from the moment it lands, so a
// slide off a button does not suddenly steer the car.
enum TouchRole { TR_FREE = -1, TR_STICK = 1, TR_LOOK = 2, TR_BTN = 3, TR_MAP = 4,
                 TR_DEAD = 5 };

struct TouchSlot {
  int32_t id = -1;
  int role = TR_FREE;
  int btn = -1;
  float x = 0, y = 0;    // current position
  float x0 = 0, y0 = 0;  // where the finger landed
};
TouchSlot gTouch[10];
float gPinchDist = 0.0f;

int touchFind(int32_t id) {
  for (int i = 0; i < 10; i++)
    if (gTouch[i].id == id) return i;
  return -1;
}

int touchNew(int32_t id) {
  for (int i = 0; i < 10; i++) {
    if (gTouch[i].id < 0) {
      gTouch[i] = TouchSlot{};
      gTouch[i].id = id;
      return i;
    }
  }
  return -1;
}

void touchDrop(int slot) {
  if (slot < 0) return;
  gTouch[slot] = TouchSlot{};
  gPinchDist = 0.0f;
}

void zeroControls() {
  g.steer = 0.0f;
  g.gas = g.brake = false;
  g.moveX = g.moveZ = 0.0f;
  g.runHeld = g.jumpHeld = g.enterHeld = g.punchHeld = false;
  g.punchPressed = false;
}

// Buttons that stay pressed while the finger stays on them.
void refreshHolds() {
  bool car = false, second = false, third = false, fist = false;
  for (const TouchSlot& t : gTouch) {
    if (t.id < 0 || t.role != TR_BTN) continue;
    if (t.btn == 0) car = true;
    else if (t.btn == 1) second = true;
    else if (t.btn == 2) third = true;
    else if (t.btn == 3) fist = true;
  }
  g.enterHeld = car;
  if (g.game.onFoot) {
    g.jumpHeld = second;
    g.runHeld = third;
    g.punchHeld = fist;
    g.gas = false;
    g.brake = false;
  } else {
    g.jumpHeld = false;
    g.runHeld = false;
    g.gas = second;
    g.brake = third;
  }
}

// The left pad: walk while on foot, steer while driving.
void updateStick(const pp::hud::Layout& L) {
  float sx = 0.0f, sy = 0.0f;
  bool held = false;
  for (const TouchSlot& t : gTouch) {
    if (t.id < 0 || t.role != TR_STICK) continue;
    const float dx = (t.x - L.px(L.stickX)) / L.ps(L.stickR);
    const float dy = (t.y - L.py(L.stickY)) / L.ps(L.stickR);
    const float len = std::hypot(dx, dy);
    const float k = len > 1.0f ? 1.0f / len : 1.0f;
    sx = dx * k;
    sy = dy * k;
    held = true;
    break;
  }
  if (!held) {
    g.steer = 0.0f;
    g.moveX = 0.0f;
    g.moveZ = 0.0f;
    return;
  }
  g.steer = pp::clampf(sx, -1.0f, 1.0f);
  g.moveX = pp::clampf(sx, -1.0f, 1.0f);
  g.moveZ = pp::clampf(-sy, -1.0f, 1.0f);   // push up to walk forward
}

int32_t handleInput(android_app* app, AInputEvent* event) {
  (void)app;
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
  const pp::hud::Layout L = pp::hud::makeLayout(w, h);

  // Title screen: the first tap starts the game. No other touch does anything.
  if (!g.started) {
    if (masked == AMOTION_EVENT_ACTION_DOWN) {
      g.started = true;
      zeroControls();
    }
    return 1;
  }

  const bool onFoot = g.game.onFoot;
  // A finger can be a few pixels off the drawn circle and still press it.
  const float pad = 1.12f;

  if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
    const int32_t id = AMotionEvent_getPointerId(event, index);
    const float x = AMotionEvent_getX(event, index);
    const float y = AMotionEvent_getY(event, index);
    const int slot = touchNew(id);
    if (slot < 0) return 1;
    gTouch[slot].x = x;
    gTouch[slot].y = y;
    gTouch[slot].x0 = x;
    gTouch[slot].y0 = y;
    gTouch[slot].role = TR_DEAD;

    // The whole city map is open: any tap closes it.
    if (g.hud.fullMap) {
      g.hud.fullMap = false;
      zeroControls();
      return 1;
    }
    // A finger on the round minimap: a tap opens the whole map, two fingers
    // pinch the map. The tap is decided when the finger lifts.
    if (pp::hud::hitCircle(x, y, L.mapCX, L.mapCY, L.mapR * 1.10f)) {
      gTouch[slot].role = TR_MAP;
      return 1;
    }
    // PLACE: one tap moves the car to the next real site (tour).
    if (!onFoot && pp::hud::hitCircle(x, y, L.px(L.placeX), L.py(L.placeY),
                                      L.ps(L.placeR) * 1.25f)) {
      g.tourNext = true;
      gTouch[slot].role = TR_DEAD;
      return 1;
    }

    int btn = -1;
    if (onFoot) {
      if (pp::hud::hitCircle(x, y, L.px(L.carX), L.py(L.carY), L.ps(L.carR) * pad)) btn = 0;
      else if (pp::hud::hitCircle(x, y, L.px(L.jumpX), L.py(L.jumpY), L.ps(L.jumpR) * pad)) btn = 1;
      else if (pp::hud::hitCircle(x, y, L.px(L.runX), L.py(L.runY), L.ps(L.runR) * pad)) btn = 2;
      else if (pp::hud::hitCircle(x, y, L.px(L.punchX), L.py(L.punchY), L.ps(L.punchR) * pad)) btn = 3;
    } else {
      if (pp::hud::hitCircle(x, y, L.px(L.exitX), L.py(L.exitY), L.ps(L.exitR) * pad)) btn = 0;
      else if (pp::hud::hitCircle(x, y, L.px(L.gasX), L.py(L.gasY), L.ps(L.gasR) * pad)) btn = 1;
      else if (pp::hud::hitCircle(x, y, L.px(L.brakeX), L.py(L.brakeY), L.ps(L.brakeR) * pad)) btn = 2;
    }
    if (btn >= 0) {
      gTouch[slot].role = TR_BTN;
      gTouch[slot].btn = btn;
      if (btn == 0) {
        if (onFoot) g.enterCar = true;
        else g.exitCar = true;
      } else if (onFoot && btn == 1) {
        g.jumpPressed = true;
      } else if (onFoot && btn == 3) {
        g.punchPressed = true;
      }
      refreshHolds();
      return 1;
    }
    if (pp::hud::hitCircle(x, y, L.px(L.stickX), L.py(L.stickY), L.ps(L.stickR) * 1.25f)) {
      gTouch[slot].role = TR_STICK;
      updateStick(L);
      return 1;
    }
    // Anywhere else: drag to look around.
    gTouch[slot].role = TR_LOOK;
    return 1;
  }

  if (masked == AMOTION_EVENT_ACTION_MOVE) {
    // Move every finger we know about. One finger looks around; two fingers
    // pinch (the camera on the street, the map on the minimap).
    int free1 = -1, free2 = -1, nfree = 0;
    for (int i = 0; i < 10; i++) {
      if (gTouch[i].id < 0) continue;
      if (gTouch[i].role != TR_LOOK && gTouch[i].role != TR_MAP) continue;
      if (nfree == 0) free1 = i;
      else if (nfree == 1) free2 = i;
      nfree++;
    }
    for (int32_t i = 0; i < count; i++) {
      const int32_t id = AMotionEvent_getPointerId(event, i);
      const int slot = touchFind(id);
      if (slot < 0) continue;
      const float x = AMotionEvent_getX(event, i);
      const float y = AMotionEvent_getY(event, i);
      // With two fingers down the drag must not also swing the view.
      if (nfree < 2 && gTouch[slot].role == TR_LOOK && !g.hud.fullMap) {
        g.lookX -= (x - gTouch[slot].x) * 0.0060f;
        g.lookY -= (y - gTouch[slot].y) * 0.0060f;
      }
      gTouch[slot].x = x;
      gTouch[slot].y = y;
    }
    updateStick(L);

    if (nfree >= 2 && free1 >= 0 && free2 >= 0) {
      const float dx = gTouch[free1].x - gTouch[free2].x;
      const float dy = gTouch[free1].y - gTouch[free2].y;
      const float d = std::hypot(dx, dy);
      if (gPinchDist > 1.0f && d > 1.0f) {
        const float mx = (gTouch[free1].x + gTouch[free2].x) * 0.5f;
        const float my = (gTouch[free1].y + gTouch[free2].y) * 0.5f;
        const bool onMap = pp::hud::hitCircle(mx, my, L.mapCX, L.mapCY, L.mapR * 2.2f);
        if (onMap) {
          g.hud.minimapRange =
              pp::clampf(g.hud.minimapRange * (gPinchDist / d), 90.0f, 900.0f);
        } else {
          g.zoom += (d - gPinchDist) / (h * 0.5f);
        }
      }
      gPinchDist = d;
    } else {
      gPinchDist = 0.0f;
    }
    return 1;
  }

  if (masked == AMOTION_EVENT_ACTION_POINTER_UP) {
    const int32_t id = AMotionEvent_getPointerId(event, index);
    touchDrop(touchFind(id));
    refreshHolds();
    updateStick(L);
    return 1;
  }
  if (masked == AMOTION_EVENT_ACTION_UP) {
    const int slot = touchFind(AMotionEvent_getPointerId(event, 0));
    if (slot >= 0 && gTouch[slot].role == TR_MAP && !g.hud.fullMap) {
      // A tap on the minimap (not a pinch drag) opens the whole city map.
      const float moved = std::hypot(gTouch[slot].x - gTouch[slot].x0,
                                     gTouch[slot].y - gTouch[slot].y0);
      if (moved < 26.0f) g.hud.fullMap = true;
    }
    touchDrop(slot);
    refreshHolds();
    updateStick(L);
    gPinchDist = 0.0f;
    return 1;
  }
  if (masked == AMOTION_EVENT_ACTION_CANCEL) {
    for (int i = 0; i < 10; i++) gTouch[i] = TouchSlot{};
    zeroControls();
    gPinchDist = 0.0f;
    return 1;
  }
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

    // The title screen keeps the city still until the player taps START.
    const bool title = !g.started;
    g.hud.title = title;
    g.hud.titleTime = static_cast<float>(now - g.startTime);
    if (title) g.hud.fullMap = false;

    // Nothing moves while the whole city map is open or the title shows.
    const bool mapOpen = g.hud.fullMap || title;
    pp::InputState in;
    in.steer = mapOpen ? 0.0f : g.steer;
    in.throttle = (!mapOpen && g.gas) ? 1.0f : 0.0f;
    in.brake = (!mapOpen && g.brake) ? 1.0f : 0.0f;
    in.moveX = mapOpen ? 0.0f : g.moveX;
    in.moveZ = mapOpen ? 0.0f : g.moveZ;
    in.run = !mapOpen && g.runHeld;
    in.jump = !mapOpen && g.jumpPressed;
    in.punch = !mapOpen && g.game.onFoot && g.punchPressed;
    in.enterCar = !mapOpen && g.game.onFoot && g.enterCar;
    in.exitCar = !mapOpen && !g.game.onFoot && g.exitCar;
    in.lookX = mapOpen ? 0.0f : g.lookX;
    in.lookY = mapOpen ? 0.0f : g.lookY;
    in.zoom = mapOpen ? 0.0f : g.zoom;
    if (!title) g.game.update(dt, in);
    // PLACE button: put the player on the nearest road beside the next real
    // site, facing it. Traffic and people respawn around the new spot.
    if (g.tourNext && !mapOpen) {
      g.tourNext = false;
      g.tourIndex = (g.tourIndex + 1) % pp::kLandmarkCount;
      const pp::LandmarkDef& d = pp::kLandmarks[g.tourIndex];
      float wx = 0.0f, wz = 0.0f;
      g.game.worldFromLatLon(d.lat, d.lon, &wx, &wz);
      float rx = wx, rz = wz, rh = d.heading;
      if (g.game.map.nearestRoadPoint(wx, wz, 500.0f, &rx, &rz, &rh)) {
        const float face = std::atan2(wx - rx, wz - rz);
        g.game.resetPlayer(rx, rz, face);
      } else {
        g.game.resetPlayer(wx, wz, rh);
      }
      g.game.respawnActors();
      flog("tour: place %d/%d %s at %.1f,%.1f", g.tourIndex + 1, pp::kLandmarkCount,
           d.label, g.game.px, g.game.pz);
    }
    g.tourNext = false;
    g.enterCar = false;
    g.exitCar = false;
    g.jumpPressed = false;
    g.punchPressed = false;
    g.lookX = 0.0f;
    g.lookY = 0.0f;
    g.zoom = 0.0f;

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
    g.hud.punchHeld = g.punchHeld;
    g.hud.health = g.game.health;
    g.hud.armor = g.game.armor;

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
