// Phnom Penh Drive — Android entry point.
// NativeActivity + EGL + OpenGL ES 3. All game code is C++, no Java, no WebView.

#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <signal.h>
#include <unistd.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "core_game.h"
#include "core_math.h"
#include "mesh_landmarks.h"
#include "render_gl.h"
#include "splash.h"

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
  pp::Splash splash;
  pp::HudState hud;

  bool gameReady = false;
  bool rendererReady = false;
  bool initFailed = false;
  bool firstFrameLogged = false;
  bool assetsLoaded = false;
  bool radioActive = false;
  int frameCount = 0;
  std::vector<uint8_t> mapBytes;

  float steer = 0.0f;
  float moveY = 0.0f;
  bool gas = false, brake = false, enterExit = false;
  bool mapPanning = false;
  float mapPanLastX = 0.0f, mapPanLastY = 0.0f;
  double startTime = 0.0;

  // loading screen
  double splashStart = 0.0;   // first splash frame
  double holdUntil = 0.0;     // splash stays opaque until then, then fades
  float loadProgress = 0.0f;
  bool splashTried = false;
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

void setCarRadio(android_app* app, bool active) {
  if (!app || !app->activity || !app->activity->vm || !app->activity->clazz) return;
  JNIEnv* env = nullptr;
  bool attached = false;
  const jint getEnvRes =
      app->activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
  if (getEnvRes == JNI_EDETACHED) {
    if (app->activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    attached = true;
  } else if (getEnvRes != JNI_OK || !env) {
    return;
  }
  jclass cls = env->GetObjectClass(app->activity->clazz);
  if (cls) {
    jmethodID mid = env->GetMethodID(cls, "setCarRadio", "(Z)V");
    if (mid) {
      env->CallVoidMethod(app->activity->clazz, mid, active ? JNI_TRUE : JNI_FALSE);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(cls);
  }
  if (attached) app->activity->vm->DetachCurrentThread();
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

  const EGLint depthOptions[3] = {24, 16, 0};
  const int sampleOptions[2] = {4, 0};
  EGLConfig config = nullptr;
  for (int s = 0; s < 2 && !config; s++) {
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
      if (eglChooseConfig(g.display, attrs, &config, 1, &found) && found > 0) {
        EGLint depth = 0;
        eglGetConfigAttrib(g.display, config, EGL_DEPTH_SIZE, &depth);
        if (depth < depthOptions[i]) config = nullptr;
      } else {
        config = nullptr;
      }
      if (config) flog("egl: config depth=%d msaa=%dx ok", depthOptions[i], sampleOptions[s]);
    }
  }
  if (!config) {
    flog("egl: no ES3 window config");
    return false;
  }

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
    g.splash.shutdown();
    g.splashTried = false;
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

constexpr float kSplashMinSeconds = 2.4f;  // logo stays up at least this long
constexpr float kSplashFadeSeconds = 0.7f;

void ensureSplash(android_app* app) {
  if (g.splash.ready() || g.splashTried) return;
  g.splashTried = true;  // one attempt per GL context; the game still loads without it
  std::vector<uint8_t> png;
  if (readAsset(app, "splash.png", png) && g.splash.init(png)) {
    flog("splash ready");
  } else {
    flog("splash.png missing or invalid; loading without splash art");
  }
  if (g.splashStart == 0.0) g.splashStart = nowSeconds();
}

void drawSplashFrame(float alpha) {
  glClearColor(0.02f, 0.01f, 0.05f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  g.splash.draw(g.width, g.height, g.loadProgress, alpha);
  eglSwapBuffers(g.display, g.surface);
}

// Runs ONE loading stage per call, so the loop can redraw the splash between stages.
void initStep(android_app* app) {
  if (!g.assetsLoaded) {
    if (!readAsset(app, "map.ppmap", g.mapBytes)) {
      flog("ERROR: cannot read assets/map.ppmap");
      g.initFailed = true;
      return;
    }
    flog("map.ppmap loaded: %zu bytes", g.mapBytes.size());
    g.assetsLoaded = true;
    g.loadProgress = 0.12f;
    return;
  }

  if (!g.gameReady) {
    if (!g.game.init(g.mapBytes.data(), g.mapBytes.size())) {
      flog("ERROR: map rejected: %s", g.game.map.lastError());
      g.initFailed = true;
      return;
    }
    const size_t cleared = pp::removeLandmarkOverlappingBuildings(g.game, g.game.map);
    flog("cleared %zu OSM buildings overlapping 3D landmarks", cleared);
    // Spawn on Norodom Blvd facing Independence Monument (0, 0) with parked Tuk-Tuk
    g.game.resetPlayer(0.0f, 38.0f, 3.14159265f);
    g.game.model = pp::VEH_SEDAN;
    g.game.onFoot = true;
    g.game.px = g.game.carX - std::cos(g.game.carHeading) * 2.4f;
    g.game.pz = g.game.carZ + std::sin(g.game.carHeading) * 2.4f;
    g.game.camX = g.game.px - std::sin(g.game.heading) * 2.55f;
    g.game.camZ = g.game.pz - std::cos(g.game.heading) * 2.55f;
    g.game.camY = 1.62f;
    g.game.camFov = 0.80f;
    g.gameReady = true;
    g.loadProgress = 0.45f;
    flog("map ready: %zu roads, %zu buildings, spawn %.1f,%.1f heading %.2f",
         g.game.map.roads.size(), g.game.map.buildings.size(), g.game.px,
         g.game.pz, g.game.heading);
    return;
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
    g.loadProgress = 1.0f;
    flog("renderer ready");
    g.startTime = nowSeconds();
    if (g.holdUntil == 0.0) {
      const double minEnd = g.splashStart + kSplashMinSeconds;
      g.holdUntil = nowSeconds() > minEnd ? nowSeconds() : minEnd;
    }
  }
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

  const float ax = w / h;
  const bool isDown = (masked == AMOTION_EVENT_ACTION_DOWN ||
                       masked == AMOTION_EVENT_ACTION_POINTER_DOWN);

  // Full-screen interactive map mode: tap CLOSE/+/-/CENTER or drag to pan.
  if (g.hud.fullMap) {
    g.steer = 0.0f;
    g.moveY = 0.0f;
    g.gas = false;
    g.brake = false;
    if (count > 0) {
      const float sx = AMotionEvent_getX(event, 0);
      const float sy = AMotionEvent_getY(event, 0);
      const float hx = (2.0f * sx / w - 1.0f) * ax;
      const float hy = 1.0f - 2.0f * sy / h;
      if (isDown) {
        if (hx > ax - 0.28f && hy > 0.74f) {
          g.hud.fullMap = false;
          g.mapPanning = false;
          return 1;
        }
        if (std::hypot(hx - (ax - 0.14f), hy - (-0.48f)) < 0.13f) {
          g.hud.fullMapRange = std::max(350.0f, g.hud.fullMapRange * 0.68f);
          return 1;
        }
        if (std::hypot(hx - (ax - 0.14f), hy - (-0.74f)) < 0.13f) {
          g.hud.fullMapRange = std::min(3500.0f, g.hud.fullMapRange * 1.45f);
          return 1;
        }
        if (hx < -ax + 0.42f && hy < -0.60f) {
          g.hud.fullMapCenterX = g.game.px;
          g.hud.fullMapCenterZ = g.game.pz;
          return 1;
        }
        g.mapPanning = true;
        g.mapPanLastX = sx;
        g.mapPanLastY = sy;
      } else if (masked == AMOTION_EVENT_ACTION_MOVE && g.mapPanning) {
        const float dx = sx - g.mapPanLastX;
        const float dy = sy - g.mapPanLastY;
        g.mapPanLastX = sx;
        g.mapPanLastY = sy;
        const float mPerPx = (2.0f * g.hud.fullMapRange) / h;
        g.hud.fullMapCenterX = pp::clampf(g.hud.fullMapCenterX - dx * mPerPx,
                                          g.game.map.minX, g.game.map.maxX);
        g.hud.fullMapCenterZ = pp::clampf(g.hud.fullMapCenterZ - dy * mPerPx,
                                          g.game.map.minZ, g.game.map.maxZ);
      } else if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_CANCEL) {
        g.mapPanning = false;
      }
    }
    return 1;
  }

  // Tap on circular minimap in top-left corner to open Full Map
  if (isDown && index >= 0 && index < count) {
    const float sx = AMotionEvent_getX(event, index);
    const float sy = AMotionEvent_getY(event, index);
    const float mmPixels = std::min(w, h) * 0.28f;
    const float mmCx = 0.035f * w + mmPixels * 0.5f;
    const float mmCy = 0.045f * h + mmPixels * 0.5f;
    if (std::hypot(sx - mmCx, sy - mmCy) <= mmPixels * 0.54f) {
      g.hud.fullMap = true;
      g.hud.fullMapCenterX = g.game.px;
      g.hud.fullMapCenterZ = g.game.pz;
      g.hud.fullMapRange = 1600.0f;
      g.mapPanning = false;
      g.steer = 0.0f;
      g.moveY = 0.0f;
      g.gas = false;
      g.brake = false;
      return 1;
    }
  }

  float steer = 0.0f, moveY = 0.0f;
  bool gas = false, brake = false;
  const bool onFoot = g.game.onFoot;
  const bool canCar = g.game.nearVehicle(6.0f);
  const float joyX = -ax + 0.34f, joyY = -0.58f;
  const float leftSteerX = -ax + 0.23f, rightSteerX = -ax + 0.58f, steerY = -0.60f;
  const float gasX = onFoot ? (ax - 0.25f) : (ax - 0.23f);
  const float gasY = onFoot ? -0.60f : -0.58f;
  const float brkX = onFoot ? (ax - 0.60f) : (ax - 0.59f);
  const float brkY = onFoot ? -0.68f : -0.64f;
  const float carX = onFoot ? (ax - 0.42f) : (ax - 0.40f);
  const float carY = onFoot ? -0.30f : -0.26f;

  for (int32_t i = 0; i < count; i++) {
    if (masked == AMOTION_EVENT_ACTION_POINTER_UP && i == index) continue;
    const float sx = AMotionEvent_getX(event, i);
    const float sy = AMotionEvent_getY(event, i);
    // Convert screen pixels to HUD aspect-space [-ax, ax] x [-1, 1]
    const float hx = (2.0f * sx / w - 1.0f) * ax;
    const float hy = 1.0f - 2.0f * sy / h;

    if (hx < 0.0f) {
      if (onFoot) {
        steer = pp::clampf((hx - joyX) / 0.22f, -1.0f, 1.0f);
        moveY = pp::clampf((hy - joyY) / 0.22f, -1.0f, 1.0f);
      } else {
        float dL = std::hypot(hx - leftSteerX, hy - steerY);
        float dR = std::hypot(hx - rightSteerX, hy - steerY);
        if (dL < 0.22f) steer = -1.0f;
        else if (dR < 0.22f) steer = 1.0f;
      }
    } else {
      float dCar = std::hypot(hx - carX, hy - carY);
      float dGas = std::hypot(hx - gasX, hy - gasY);
      float dBrk = std::hypot(hx - brkX, hy - brkY);
      if (canCar && isDown && i == index && dCar < 0.20f) {
        g.enterExit = true;
      } else if (dGas < 0.28f) {
        gas = true;
      } else if (dBrk < 0.24f) {
        brake = true;
      }
    }
  }
  if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_CANCEL) {
    steer = 0.0f;
    moveY = 0.0f;
    gas = false;
    brake = false;
  }
  g.steer = steer;
  g.moveY = moveY;
  g.gas = gas;
  g.brake = brake;
  return 1;
}

}  // namespace

void android_main(android_app* app) {
  app->onAppCmd = [](android_app* a, int32_t cmd) {
    switch (cmd) {
      case APP_CMD_INIT_WINDOW:
        flog("cmd: INIT_WINDOW");
        if (a->window) initEgl(a);  // assets load in the main loop, behind the splash
        break;
      case APP_CMD_TERM_WINDOW:
        flog("cmd: TERM_WINDOW");
        if (g.radioActive) {
          g.radioActive = false;
          setCarRadio(a, false);
        }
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
        if (g.radioActive) {
          g.radioActive = false;
          setCarRadio(a, false);
        }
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
    int events = 0;
    android_poll_source* source = nullptr;
    while (ALooper_pollAll(8, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
      if (source) source->process(app, source);
      if (app->destroyRequested) break;
    }
    if (g.display == EGL_NO_DISPLAY || g.surface == EGL_NO_SURFACE) continue;
    if (!g.gameReady || !g.rendererReady) {
      if (g.initFailed) continue;
      ensureSplash(app);
      // Bar creeps toward the next milestone so it never looks frozen.
      const float shown = g.loadProgress + (!g.assetsLoaded ? 0.04f : (!g.gameReady ? 0.12f : 0.25f));
      const float keep = g.loadProgress;
      g.loadProgress = shown;
      drawSplashFrame(1.0f);
      g.loadProgress = keep;
      initStep(app);
      last = nowSeconds();
      continue;
    }
    if (nowSeconds() < g.holdUntil) {
      drawSplashFrame(1.0f);
      last = nowSeconds();
      continue;
    }

    const double now = nowSeconds();
    float dt = static_cast<float>(now - last);
    last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.0f) dt = 0.0f;

    pp::InputState in;
    in.steer = g.steer;
    in.moveY = g.moveY;
    in.throttle = g.gas ? 1.0f : 0.0f;
    in.brake = g.brake ? 1.0f : 0.0f;
    in.jump = g.brake;
    in.enterExit = g.enterExit;
    g.enterExit = false;
    in.brake = g.brake ? 1.0f : 0.0f;
    g.game.update(dt, in);
    const bool wantRadio = !g.game.onFoot;
    if (wantRadio != g.radioActive) {
      g.radioActive = wantRadio;
      setCarRadio(app, wantRadio);
    }

    g.hud.steer = g.game.steerSmooth;
    g.hud.throttle = in.throttle;
    g.hud.brake = in.brake;
    g.hud.gasHeld = g.gas;
    g.hud.brakeHeld = g.brake;

    g.renderer.draw(g.game, g.hud, static_cast<float>(now - g.startTime));
    if (g.splash.ready()) {
      const float fade = 1.0f - static_cast<float>((now - g.holdUntil) / kSplashFadeSeconds);
      if (fade > 0.0f) g.splash.draw(g.width, g.height, 1.0f, fade);
    }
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
