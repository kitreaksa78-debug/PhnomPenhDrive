#include "render_gl.h"

#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "actor_atlas_gen.h"
#include "car_atlas_gen.h"
#include "core_math.h"
#include "pp_image.h"

namespace pp {
namespace {

const V3 kSun = {0.44f, 0.62f, 0.35f};
const V3 kFogColor = {0.70f, 0.78f, 0.88f};
const float kFogDensity = 0.00078f;
const float kViewDistance = 620.0f;

// ------------------------------------------------------------- shaders ----

const char* kTexVS = R"GLSL(#version 300 es
in vec3 aPos; in vec2 aUV; in vec3 aTint;
uniform mat4 uMVP;
uniform mat4 uLightVP;
out vec2 vUV; out vec3 vTint; out vec3 vWorld; out vec4 vShadowCoord;
void main() {
  vUV = aUV;
  vTint = aTint;
  vWorld = aPos;
  vShadowCoord = uLightVP * vec4(aPos, 1.0);
  gl_Position = uMVP * vec4(aPos, 1.0);
})GLSL";

const char* kTexFS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV; in vec3 vTint; in vec3 vWorld; in vec4 vShadowCoord;
uniform sampler2D uTex;
uniform sampler2D uShadowTex;
uniform sampler2D uAsphaltTex;
uniform sampler2D uAsphaltNorm;
uniform vec3 uCam; uniform vec3 uFogColor; uniform float uFog;
uniform float uAlphaTest;
uniform vec3 uDayColor;
uniform float uNight;
out vec4 o;
float texHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float texNoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(texHash(i), texHash(i + vec2(1.0, 0.0)), u.x),
             mix(texHash(i + vec2(0.0, 1.0)), texHash(i + vec2(1.0, 1.0)), u.x), u.y);
}
float sampleTexShadow(vec4 sc) {
  vec3 proj = sc.xyz / sc.w;
  proj = proj * 0.5 + 0.5;
  if (proj.x < 0.01 || proj.x > 0.99 || proj.y < 0.01 || proj.y > 0.99 || proj.z > 1.0)
    return 1.0;
  float texel = 1.0 / 2048.0;
  float sh = 0.0;
  for (int x = -1; x <= 1; x++) {
    for (int y = -1; y <= 1; y++) {
      float d = texture(uShadowTex, proj.xy + vec2(float(x), float(y)) * texel).r;
      sh += (proj.z - 0.0016 <= d) ? 1.0 : 0.0;
    }
  }
  return mix(0.30, 1.0, sh / 9.0);
}
void main() {
  vec3 c;
  float flatAlpha = 1.0;
  float emissive = 0.0;
  bool isRoadSurface = false;
  if (vUV.x < 0.0) {
    c = vTint;
    flatAlpha = clamp(-vUV.y, 0.0, 1.0);
    if (flatAlpha > 0.98 && vWorld.y < 0.25) {
      isRoadSurface = true;
      vec3 asp = texture(uAsphaltTex, vWorld.xz * 0.16).rgb;
      c = mix(c, c * (asp * 3.8), 0.72);
    }
  } else {
    vec4 t = texture(uTex, vUV);
    if (t.a < uAlphaTest) discard;
    c = t.rgb * vTint;
    emissive = t.a;
  }

  // Screen-space geometric normal for crisp 3D sun/sky directional shading on buildings & roads
  vec3 dpdx = dFdx(vWorld);
  vec3 dpdy = dFdy(vWorld);
  vec3 N = cross(dpdx, dpdy);
  float nLen = length(N);
  N = (nLen > 1e-6) ? (N / nLen) : vec3(0.0, 1.0, 0.0);
  if (N.y < 0.0 && vWorld.y < 0.3) N = -N;
  vec3 L = normalize(vec3(0.44, 0.62, 0.35));
  float NdotL = max(dot(N, L), 0.0);
  float sh = mix(1.0, sampleTexShadow(vShadowCoord), 1.0 - uNight * 0.85);

  vec3 skyAmb = mix(vec3(0.28, 0.36, 0.50), vec3(0.06, 0.08, 0.14), uNight);
  vec3 sunLight = uDayColor * (0.42 + 0.88 * NdotL) * sh;
  // Subtle ground-contact AO at building bases
  float baseAO = (vUV.x >= 0.0) ? mix(0.76, 1.0, smoothstep(0.0, 2.2, vWorld.y)) : 1.0;
  c = c * (sunLight + skyAmb * 0.32) * baseAO;

  // Normal-mapped asphalt sun sheen on roads
  if (isRoadSurface) {
    vec4 nm = texture(uAsphaltNorm, vWorld.xz * 0.16);
    vec3 aspN = normalize(vec3((nm.x * 2.0 - 1.0) * 0.35, 1.0, (nm.y * 2.0 - 1.0) * 0.35));
    vec3 V = normalize(uCam - vWorld);
    vec3 H = normalize(V + L);
    float spec = pow(max(dot(aspN, H), 0.0), mix(18.0, 44.0, 1.0 - nm.a)) * (1.0 - uNight) * sh;
    c += uDayColor * spec * 0.18;
  }

  // Warm street-lamp glow pools along roads at night
  float lampGrid = smoothstep(0.65, 1.0, sin(vWorld.x * 0.22) * sin(vWorld.z * 0.22));
  c += vec3(0.95, 0.72, 0.36) * lampGrid * uNight * 0.16 * (1.0 - step(2.5, vWorld.y));
  c += vec3(1.0, 0.76, 0.42) * emissive * uNight * 0.72;
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  c = mix(c, uFogColor, clamp(fog, 0.0, 1.0));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  o = vec4(pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)), flatAlpha);
})GLSL";

const char* kGroundVS = R"GLSL(#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
out vec3 vWorld;
void main() {
  vWorld = aPos;
  gl_Position = uMVP * vec4(aPos, 1.0);
})GLSL";

const char* kGroundFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorld;
uniform vec3 uCam; uniform vec3 uFogColor; uniform float uFog;
uniform sampler2D uGrassTex;
out vec4 o;
float hash(vec2 p) { return fract(sin(dot(p, vec2(41.3, 289.1))) * 8734.53); }
float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x),
             mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y);
}
void main() {
  vec2 p = vWorld.xz;
  float n = noise(p * 0.35) * 0.5 + noise(p * 1.7) * 0.3 + noise(p * 9.0) * 0.2;
  vec3 dirt = vec3(0.20, 0.18, 0.15);
  vec3 paving = vec3(0.30, 0.29, 0.27);
  vec3 grass = texture(uGrassTex, p * 0.09).rgb;
  vec3 col = mix(dirt, mix(paving, grass * 1.15, 0.65), smoothstep(0.28, 0.72, n));
  // faint paving joints every 3 m
  vec2 g = abs(fract(p / 3.0) - 0.5);
  col *= 0.93 + 0.07 * step(0.45, max(g.x, g.y));
  col *= 0.88 + 0.22 * n;
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
})GLSL";

const char* kWaterVS = R"GLSL(#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
out vec3 vWorld;
void main() {
  vWorld = aPos;
  gl_Position = uMVP * vec4(aPos, 1.0);
})GLSL";

const char* kWaterFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorld;
uniform vec3 uCam; uniform vec3 uFogColor; uniform float uFog; uniform float uTime;
uniform vec4 uPlayer; // (px, pz, speed, swimming)
out vec4 o;

float wHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float wNoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(wHash(i), wHash(i + vec2(1.0, 0.0)), u.x),
             mix(wHash(i + vec2(0.0, 1.0)), wHash(i + vec2(1.0, 1.0)), u.x), u.y);
}
float wFbm(vec2 p) {
  float v = 0.0, a = 0.5;
  for (int i = 0; i < 4; i++) { v += a * wNoise(p); p *= 2.03; a *= 0.5; }
  return v;
}

// Travelling wave slope + height contribution
vec3 wave(vec2 p, vec2 dir, float f, float h, float sp) {
  vec2 d = normalize(dir);
  float ph = dot(p, d) * f + uTime * sp;
  return vec3(d * (cos(ph) * f * h), sin(ph) * h);
}

void main() {
  vec2 p = vWorld.xz;
  float dist = length(uCam - vWorld);

  // 6-octave Gerstner-style river swells + cross-chop
  vec3 w = wave(p, vec2( 0.92,  0.38), 0.28, 0.14, 1.10)
         + wave(p, vec2(-0.45,  0.89), 0.56, 0.075, 1.45)
         + wave(p, vec2( 0.72, -0.69), 1.15, 0.036, 1.95)
         + wave(p, vec2(-0.88, -0.47), 2.10, 0.018, 2.55);

  // Micro capillary ripples (fade cleanly with distance)
  float microFade = exp(-dist * 0.014);
  vec2 microN = vec2(
    wFbm(p * 1.15 + vec2(uTime * 0.35, -uTime * 0.22)) - 0.5,
    wFbm(p * 1.25 + vec2(-uTime * 0.28, uTime * 0.31) + 7.3) - 0.5
  ) * 0.28 * microFade;

  vec2 g = w.xy + microN;

  // Interactive player/vehicle water physics: concentric ripples + frothy foam wake
  vec2 dp = p - uPlayer.xy;
  float rDist = length(dp);
  float foam = 0.0;
  if (rDist < 28.0 && (uPlayer.w > 0.5 || rDist < 12.0)) {
    float spd = clamp(abs(uPlayer.z) * 0.18 + uPlayer.w * 0.65, 0.15, 1.8);
    float ringEnv = exp(-rDist * 0.16) * spd;
    float ringWave = sin(rDist * 2.8 - uTime * 7.5);
    vec2 rDir = (rDist > 0.05) ? (dp / rDist) : vec2(0.0, 1.0);
    g += rDir * ringWave * 0.34 * ringEnv;
    // White wake & splash foam around player/vehicle in water
    float froth = wNoise(p * 2.4 + vec2(uTime * 0.9, -uTime * 0.7));
    foam += smoothstep(0.35, 0.85, (1.0 - smoothstep(0.5, 5.5 + spd * 2.5, rDist)) + froth * 0.35) * clamp(spd, 0.3, 1.0);
  }

  // Subtle whitecap foam on wave crests
  float crestNoise = wNoise(p * 0.85 - vec2(uTime * 0.25, uTime * 0.18));
  foam += smoothstep(0.14, 0.24, w.z) * smoothstep(0.48, 0.78, crestNoise) * 0.38;
  foam = clamp(foam, 0.0, 0.95);

  vec3 N = normalize(vec3(-g.x, 1.0, -g.y));
  vec3 V = normalize(uCam - vWorld);
  vec3 R = reflect(-V, N);
  R.y = max(R.y, 0.02);

  // Schlick Fresnel reflection (GTA V / VI crisp sky + cloud mirror at grazing angles)
  float NdotV = max(dot(N, V), 0.0);
  float F = 0.03 + 0.97 * pow(1.0 - NdotV, 5.0);
  float day = clamp(dot(uFogColor, vec3(0.333)) * 1.65, 0.08, 1.0);

  vec3 skyGrad = mix(uFogColor, vec3(0.14, 0.36, 0.68) * day, clamp(R.y * 1.5, 0.0, 1.0));
  vec2 cloudUV = R.xz / (R.y + 0.18) * 0.45 + vec2(uTime * 0.012, uTime * 0.006);
  float clouds = smoothstep(0.48, 0.80, wFbm(cloudUV));
  vec3 skyRefl = mix(skyGrad, vec3(0.95, 0.97, 1.0) * day, clouds * 0.55 * (1.0 - R.y * 0.4));

  // Deep-to-shallow tropical river/ocean body + subsurface emerald-turquoise glow
  vec3 L = normalize(vec3(0.44, 0.62, 0.35));
  float sss = pow(max(dot(V, -L + N * 0.45), 0.0), 3.0) * clamp(w.z * 3.5 + 0.4, 0.0, 1.0);
  vec3 deepWater = vec3(0.03, 0.14, 0.18) * day;
  vec3 shallowScatter = vec3(0.07, 0.34, 0.32) * day;
  vec3 body = mix(deepWater, shallowScatter, clamp(sss * 0.75 + 0.22, 0.0, 1.0));

  vec3 col = mix(body, skyRefl, F);

  // Crisp sun glitter & broad specular sheen
  vec3 H = normalize(V + L);
  float specBroad = pow(max(dot(N, H), 0.0), 96.0) * 0.65;
  float specGlint = pow(max(dot(R, L), 0.0), 420.0) * 4.2;
  col += vec3(1.0, 0.94, 0.78) * (specBroad + specGlint) * day;

  // Blend white frothy foam on top
  vec3 foamCol = vec3(0.90, 0.95, 0.98) * day;
  col = mix(col, foamCol, foam);

  float fog = 1.0 - exp(-pow(dist * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  float alpha = mix(0.84, 0.98, clamp(F + foam, 0.0, 1.0));
  o = vec4(pow(max(col, vec3(0.0)), vec3(1.0 / 2.2)), alpha);
})GLSL";

const char* kHudVS = R"GLSL(#version 300 es
precision highp float;
in vec2 aPos; in vec4 aCol;
uniform mat4 uMVP;
out vec4 vCol;
out vec2 vNdc;
void main() {
  vCol = aCol;
  gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
  vNdc = gl_Position.xy / gl_Position.w;
})GLSL";

const char* kHudFS = R"GLSL(#version 300 es
precision highp float;
in vec4 vCol;
in vec2 vNdc;
uniform vec4 uClip;
out vec4 o;
void main() {
  vec4 col = vCol;
  if (uClip.z > 0.0) {
    vec2 d = (vNdc - uClip.xy) / uClip.zw;
    float r2 = dot(d, d);
    if (r2 > 1.0) discard;
    col.a *= 1.0 - smoothstep(0.96, 1.0, r2);
  }
  o = col;
})GLSL";

const char* kSkyVS = R"GLSL(#version 300 es
in vec2 aPos; out vec2 vUV;
void main() { vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.9999, 1.0); })GLSL";

const char* kSkyFS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV; uniform vec3 uSunDir; uniform float uAspect; uniform float uNight;
out vec4 o;
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x),
             mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y);
}
float fbm(vec2 p) {
  float v = 0.0, a = 0.5;
  for (int i = 0; i < 5; i++) { v += a * noise(p); p *= 2.03; a *= 0.5; }
  return v;
}
void main() {
  vec3 top = mix(vec3(0.16, 0.38, 0.74), vec3(0.02, 0.04, 0.11), uNight);
  vec3 hor = mix(vec3(0.74, 0.84, 0.95), vec3(0.09, 0.12, 0.22), uNight);
  float t = pow(clamp(vUV.y, 0.0, 1.0), 0.55);
  vec3 col = mix(hor, top, t);

  // tropical cumulus: wide, puffy bands that thin out towards the horizon
  vec2 cp = vec2((vUV.x - 0.5) * uAspect, vUV.y * 1.9) * vec2(2.6, 3.4);
  float base = fbm(cp * 0.62 + vec2(4.3, 1.7));
  float detail = fbm(cp * 1.9 + vec2(9.1, 3.3));
  float cl = smoothstep(0.46, 0.74, base * 0.78 + detail * 0.30);
  cl *= smoothstep(0.05, 0.32, vUV.y);
  float bright = 0.70 + 0.30 * smoothstep(0.45, 0.90, detail);
  vec3 cloudCol = mix(vec3(0.62, 0.67, 0.76), vec3(1.0, 0.99, 0.96), bright);
  cloudCol = mix(cloudCol, vec3(0.10, 0.12, 0.20), uNight * 0.85);
  col = mix(col, cloudCol, cl * 0.94);

  // stars at night
  float star = step(0.9982, hash(floor(vUV * vec2(720.0, 460.0))));
  star *= uNight * smoothstep(0.10, 0.42, vUV.y);
  col += vec3(star) * 0.9;

  vec2 d = vec2((vUV.x - 0.5) * uAspect, vUV.y - 0.30);
  float r = length(d);
  // sun by day, moon by night
  float sunAmt = 1.0 - uNight;
  col += vec3(1.0, 0.80, 0.52) * sin(sunAmt * 1.57) *
         (exp(-r * 7.0) * 0.45 + exp(-r * 2.0) * 0.14);
  col = mix(col, vec3(1.0, 0.97, 0.88),
            smoothstep(0.050, 0.036, r) * sunAmt * (1.0 - cl));
  vec2 md = vec2((vUV.x - 0.30) * uAspect, vUV.y - 0.52);
  float mr = length(md);
  col = mix(col, vec3(0.92, 0.94, 0.98),
            smoothstep(0.030, 0.024, mr) * uNight * (1.0 - cl));
  col += vec3(0.35, 0.40, 0.55) * exp(-mr * 9.0) * uNight * 0.5;
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
})GLSL";

// -------------------------------------------------------------- helpers ----

unsigned int compile(GLenum type, const char* src, const char** error) {
  unsigned int s = glCreateShader(type);
  glShaderSource(s, 1, &src, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetShaderInfoLog(s, sizeof(log), nullptr, log);
    std::fprintf(stderr, "shader error: %s\n", log);
    *error = "shader compile failed";
  }
  return s;
}

unsigned int linkProgram(const char* vs, const char* fs, const char** error) {
  unsigned int p = glCreateProgram();
  unsigned int a = compile(GL_VERTEX_SHADER, vs, error);
  unsigned int b = compile(GL_FRAGMENT_SHADER, fs, error);
  glAttachShader(p, a);
  glAttachShader(p, b);
  glBindAttribLocation(p, 0, "aPos");
  glBindAttribLocation(p, 1, "aUV");
  glBindAttribLocation(p, 2, "aTint");
  glBindAttribLocation(p, 3, "aCol");
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetProgramInfoLog(p, sizeof(log), nullptr, log);
    std::fprintf(stderr, "link error: %s\n", log);
    *error = "program link failed";
  }
  glDeleteShader(a);
  glDeleteShader(b);
  return p;
}


const char* kShadowVS = R"GLSL(#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
void main() {
  gl_Position = uMVP * vec4(aPos, 1.0);
})GLSL";

const char* kShadowFS = R"GLSL(#version 300 es
precision mediump float;
out vec4 o;
void main() { o = vec4(1.0); }
)GLSL";

const char* kPbrVS = R"GLSL(#version 300 es
in vec3 aPos;
in vec3 aNormal;
in vec2 aUV;
in vec3 aColor;
in vec4 aPbr;
uniform mat4 uMVP;
uniform mat4 uModel;
uniform mat4 uLightVP;
out vec3 vWorld;
out vec3 vNormal;
out vec2 vUV;
out vec3 vColor;
out vec4 vPbr;
out vec4 vShadowCoord;
void main() {
  vec4 wp = uModel * vec4(aPos, 1.0);
  vWorld = wp.xyz;
  vNormal = normalize(mat3(uModel) * aNormal);
  vUV = aUV;
  vColor = aColor;
  vPbr = aPbr;
  vShadowCoord = uLightVP * wp;
  gl_Position = uMVP * wp;
})GLSL";

const char* kPbrFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
in vec4 vPbr;
in vec4 vShadowCoord;
uniform vec3 uCam;
uniform vec3 uSunDir;
uniform vec3 uDayColor;
uniform vec3 uFogColor;
uniform float uFog;
uniform float uNight;
uniform vec3 uPaint;
uniform float uUsePaint;
uniform float uAlbedoMode;
uniform sampler2D uNormTex;
uniform sampler2D uSurfTex;
uniform sampler2D uShadowTex;
uniform sampler2D uAlbedoTex;
out vec4 o;
float sampleShadow(vec4 sc, float NdotL) {
  vec3 proj = sc.xyz / sc.w;
  proj = proj * 0.5 + 0.5;
  if (proj.x < 0.01 || proj.x > 0.99 || proj.y < 0.01 || proj.y > 0.99 || proj.z > 1.0)
    return 1.0;
  float bias = max(0.0022 * (1.0 - NdotL), 0.0006);
  float texel = 1.0 / 2048.0;
  float sh = 0.0;
  for (int x = -1; x <= 1; x++) {
    for (int y = -1; y <= 1; y++) {
      float d = texture(uShadowTex, proj.xy + vec2(float(x), float(y)) * texel).r;
      sh += (proj.z - bias <= d) ? 1.0 : 0.0;
    }
  }
  return mix(0.26, 1.0, sh / 9.0);
}
const float PI = 3.14159265;
float D_GGX(float NdotH, float r) {
  float a = r * r;
  float a2 = a * a;
  float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
  return a2 / max(PI * d * d, 0.0001);
}
float G_Schlick(float NdotV, float r) {
  float k = (r + 1.0) * (r + 1.0) / 8.0;
  return NdotV / (NdotV * (1.0 - k) + k);
}
void main() {
  vec3 N = normalize(vNormal);
  vec2 detailUV = vWorld.xz * 0.25 + vUV;
  vec3 nMap = texture(uNormTex, detailUV).xyz * 2.0 - 1.0;
  vec3 surf = texture(uSurfTex, detailUV).rgb;

  // Perturb normal gently on rough surfaces (asphalt, concrete, bark, stone)
  float rough = clamp(vPbr.x * mix(0.85, 1.15, surf.r), 0.05, 1.0);
  float metal = clamp(vPbr.y, 0.0, 1.0);
  float ao = clamp(vPbr.z * mix(0.75, 1.0, surf.g), 0.1, 1.0);
  float emissive = vPbr.w;
  N = normalize(N + vec3(nMap.x, 0.0, nMap.y) * (rough * 0.18));

  vec3 V = normalize(uCam - vWorld);
  vec3 L = normalize(uSunDir.y > 0.05 ? uSunDir : vec3(0.3, 0.7, 0.4));
  vec3 H = normalize(V + L);

  float NdotL = max(dot(N, L), 0.0);
  float NdotV = max(dot(N, V), 0.001);
  float NdotH = max(dot(N, H), 0.0);
  float VdotH = max(dot(V, H), 0.0);

  vec3 albedo = vColor;
  if (uAlbedoMode > 0.5 && uAlbedoMode < 1.5) {
    vec2 triUV = (abs(N.y) > 0.7) ? vWorld.xz * 0.28 : vec2(vWorld.x + vWorld.z, vWorld.y) * 0.28;
    vec3 st = texture(uAlbedoTex, triUV).rgb;
    albedo = mix(albedo, st * 1.15, 0.65);
  } else if (uAlbedoMode > 2.5) {
    vec3 texCol = texture(uAlbedoTex, vUV).rgb * vColor;
    if (uUsePaint > 1.5) {
      // Rich metallic car paint while keeping dark tires, grilles & tinted glass dark
      float lum = dot(texCol, vec3(0.299, 0.587, 0.114));
      float mask = smoothstep(0.14, 0.32, lum);
      albedo = mix(texCol, uPaint * (0.55 + 0.85 * lum), mask * 0.82);
    } else {
      albedo = texCol;
    }
  } else if (uAlbedoMode > 1.5 && vColor.g > vColor.r * 1.15 && vWorld.y > 2.2) {
    vec4 fol = texture(uAlbedoTex, vWorld.xz * 0.45 + vWorld.y * 0.35);
    if (fol.a < 0.32) discard;
    albedo = mix(albedo, fol.rgb * 1.15, 0.75);
  }
  if (uUsePaint > 0.5 && uUsePaint < 1.5 && metal > 0.38 && metal < 0.46 && rough < 0.22) {
    albedo = uPaint;
  }
  vec3 F0 = mix(vec3(0.04), albedo, metal);
  vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
  float D = D_GGX(NdotH, rough);
  float G = G_Schlick(NdotV, rough) * G_Schlick(NdotL, rough);
  vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
  vec3 kD = (vec3(1.0) - F) * (1.0 - metal);

  float shadow = mix(1.0, sampleShadow(vShadowCoord, NdotL), 1.0 - uNight * 0.85);
  vec3 sunRad = uDayColor * 2.6;
  vec3 Lo = (kD * albedo / PI + spec) * sunRad * NdotL * shadow;

  // GTA V / UE5-style hemisphere IBL + crisp sky/horizon reflection + automotive clearcoat
  vec3 R = reflect(-V, N);
  vec3 skyCol = mix(vec3(0.32, 0.52, 0.82), vec3(0.05, 0.07, 0.14), uNight);
  vec3 horCol = mix(vec3(0.84, 0.90, 0.98), vec3(0.10, 0.13, 0.22), uNight);
  vec3 gndCol = vec3(0.16, 0.15, 0.14) * uDayColor;
  float horBand = exp(-abs(R.y) * 4.5);
  float cloudRefl = smoothstep(0.10, 0.65, R.y) * (0.5 + 0.5 * sin(R.x * 5.0 + R.z * 3.5));
  vec3 env = mix(gndCol, skyCol, smoothstep(-0.12, 0.60, R.y));
  env = mix(env, horCol, clamp(horBand * 0.78 + cloudRefl * 0.22 * (1.0 - uNight), 0.0, 1.0));
  env += uDayColor * pow(max(dot(R, L), 0.0), 72.0) * (1.0 - rough) * 1.15 * shadow;
  bool isCarPaint = (metal > 0.35 && rough < 0.25);
  float clearcoat = isCarPaint ? (0.06 + 0.94 * pow(1.0 - NdotV, 4.0)) : 0.0;
  float coatSpec = isCarPaint ? (D_GGX(NdotH, 0.07) * 0.14 * NdotL * shadow) : 0.0;
  float wallContact = (abs(N.y) < 0.45 && vWorld.y > 0.02) ? mix(0.68, 1.0, smoothstep(0.0, 1.8, vWorld.y)) : 1.0;
  float aoFinal = ao * wallContact;
  vec3 amb = (kD * albedo * mix(gndCol, skyCol, clamp(N.y * 0.5 + 0.5, 0.0, 1.0)) * 0.72
              + env * (F * (1.0 - rough * 0.76) + vec3(clearcoat * 0.88))) * aoFinal + uDayColor * coatSpec;

  vec3 col = amb + Lo * 1.08 + albedo * emissive * (0.35 + 0.85 * uNight);

  float dist = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(dist * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(max(col, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
})GLSL";

unsigned int linkPbrProgram(const char** error) {
  auto compile = [&](GLenum type, const char* src) -> unsigned int {
    unsigned int s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[1024];
      glGetShaderInfoLog(s, sizeof(log), nullptr, log);
      std::fprintf(stderr, "pbr shader error: %s\n", log);
      *error = "pbr shader compile failed";
    }
    return s;
  };
  unsigned int p = glCreateProgram();
  unsigned int a = compile(GL_VERTEX_SHADER, kPbrVS);
  unsigned int b = compile(GL_FRAGMENT_SHADER, kPbrFS);
  glAttachShader(p, a);
  glAttachShader(p, b);
  glBindAttribLocation(p, 0, "aPos");
  glBindAttribLocation(p, 1, "aNormal");
  glBindAttribLocation(p, 2, "aUV");
  glBindAttribLocation(p, 3, "aColor");
  glBindAttribLocation(p, 4, "aPbr");
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetProgramInfoLog(p, sizeof(log), nullptr, log);
    std::fprintf(stderr, "pbr link error: %s\n", log);
    *error = "pbr program link failed";
  }
  glDeleteShader(a);
  glDeleteShader(b);
  return p;
}

struct Mesh {
  std::vector<float> v;   // x,y,z,u,v,r,g,b
  size_t vertCount() const { return v.size() / 8; }
  void vert(float x, float y, float z, float u, float vv, float r, float g, float b) {
    v.push_back(x); v.push_back(y); v.push_back(z);
    v.push_back(u); v.push_back(vv);
    v.push_back(r); v.push_back(g); v.push_back(b);
  }
  void tri(float x0, float y0, float z0, float u0, float v0,
           float x1, float y1, float z1, float u1, float v1,
           float x2, float y2, float z2, float u2, float v2,
           float r, float g, float b) {
    vert(x0, y0, z0, u0, v0, r, g, b);
    vert(x1, y1, z1, u1, v1, r, g, b);
    vert(x2, y2, z2, u2, v2, r, g, b);
  }
};

// Ear clipping triangulation of a simple polygon given in XZ.
void triangulate(const std::vector<float>& px, const std::vector<float>& pz,
                 std::vector<int>* out) {
  const int n = static_cast<int>(px.size());
  out->clear();
  if (n < 3) return;
  std::vector<int> idx(n);
  for (int i = 0; i < n; i++) idx[i] = i;

  float area = 0;
  for (int i = 0; i < n; i++) {
    const int j = (i + 1) % n;
    area += px[i] * pz[j] - px[j] * pz[i];
  }
  const bool ccw = area > 0;

  int guard = 0;
  while (static_cast<int>(idx.size()) > 3 && guard++ < n * n) {
    bool clipped = false;
    for (size_t k = 0; k < idx.size(); k++) {
      const int i0 = idx[(k + idx.size() - 1) % idx.size()];
      const int i1 = idx[k];
      const int i2 = idx[(k + 1) % idx.size()];
      const float ax = px[i0], az = pz[i0];
      const float bx = px[i1], bz = pz[i1];
      const float cx = px[i2], cz = pz[i2];
      const float cross = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
      const bool convex = ccw ? cross > 0 : cross < 0;
      if (!convex || std::fabs(cross) < 1e-6f) continue;
      bool contains = false;
      for (size_t m = 0; m < idx.size(); m++) {
        const int p = idx[m];
        if (p == i0 || p == i1 || p == i2) continue;
        const float d1 = (bx - ax) * (pz[p] - az) - (bz - az) * (px[p] - ax);
        const float d2 = (cx - bx) * (pz[p] - bz) - (cz - bz) * (px[p] - bx);
        const float d3 = (ax - cx) * (pz[p] - cz) - (az - cz) * (px[p] - cx);
        const bool neg = d1 < 0 || d2 < 0 || d3 < 0;
        const bool pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (!(neg && pos)) { contains = true; break; }
      }
      if (contains) continue;
      out->push_back(i0);
      out->push_back(i1);
      out->push_back(i2);
      idx.erase(idx.begin() + static_cast<long>(k));
      clipped = true;
      break;
    }
    if (!clipped) break;
  }
  if (idx.size() == 3) {
    out->push_back(idx[0]);
    out->push_back(idx[1]);
    out->push_back(idx[2]);
  }
}

float blockTint(uint32_t id) {
  // Stable per-building brightness variation.
  uint32_t h = id * 2654435761u;
  return 0.86f + ((h >> 9) & 0xFF) / 255.0f * 0.22f;
}

V3 roadTint(uint8_t cls) {
  switch (cls) {
    case ROAD_TRUNK: return {0.15f, 0.15f, 0.16f};
    case ROAD_PRIMARY: return {0.16f, 0.16f, 0.17f};
    case ROAD_SECONDARY: return {0.17f, 0.17f, 0.18f};
    case ROAD_TERTIARY: return {0.19f, 0.19f, 0.20f};
    case ROAD_RESIDENTIAL: return {0.22f, 0.21f, 0.20f};
    case ROAD_SERVICE: return {0.26f, 0.24f, 0.22f};
    default: return {0.36f, 0.34f, 0.30f};
  }
}

}  // namespace

// ---------------------------------------------------------------- setup ----

bool Renderer::loadTexture(const std::vector<uint8_t>& bytes, unsigned int* tex, bool repeat) {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
  if (!decodeImageRGBA(bytes.data(), bytes.size(), &w, &h, &rgba)) {
    error_ = "texture decode failed";
    return false;
  }
  glGenTextures(1, tex);
  glBindTexture(GL_TEXTURE_2D, *tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  const GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
  glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4.0f);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
  return true;
}

bool Renderer::init(const AssetLoader& loader) {
  texProg_ = linkProgram(kTexVS, kTexFS, &error_);
  groundProg_ = linkProgram(kGroundVS, kGroundFS, &error_);
  waterProg_ = linkProgram(kWaterVS, kWaterFS, &error_);
  hudProg_ = linkProgram(kHudVS, kHudFS, &error_);
  skyProg_ = linkProgram(kSkyVS, kSkyFS, &error_);
  pbrProg_ = linkPbrProgram(&error_);
  shadowProg_ = linkProgram(kShadowVS, kShadowFS, &error_);
  if (!texProg_ || !groundProg_ || !waterProg_ || !hudProg_ || !skyProg_ || !pbrProg_ || !shadowProg_) return false;

  uTexMvp_ = glGetUniformLocation(texProg_, "uMVP");
  uTexTex_ = glGetUniformLocation(texProg_, "uTex");
  uTexCam_ = glGetUniformLocation(texProg_, "uCam");
  uTexFog_ = glGetUniformLocation(texProg_, "uFog");
  uTexFogColor_ = glGetUniformLocation(texProg_, "uFogColor");
  uTexAlpha_ = glGetUniformLocation(texProg_, "uAlphaTest");
  uTexDay_ = glGetUniformLocation(texProg_, "uDayColor");
  uTexNight_ = glGetUniformLocation(texProg_, "uNight");
  uTexLightVP_ = glGetUniformLocation(texProg_, "uLightVP");
  uTexShadowTex_ = glGetUniformLocation(texProg_, "uShadowTex");
  uTexAsphalt_ = glGetUniformLocation(texProg_, "uAsphaltTex");
  uTexAsphaltNorm_ = glGetUniformLocation(texProg_, "uAsphaltNorm");
  uGroundMvp_ = glGetUniformLocation(groundProg_, "uMVP");
  uGroundGrass_ = glGetUniformLocation(groundProg_, "uGrassTex");
  uGroundCam_ = glGetUniformLocation(groundProg_, "uCam");
  uGroundFog_ = glGetUniformLocation(groundProg_, "uFog");
  uGroundFogColor_ = glGetUniformLocation(groundProg_, "uFogColor");
  uWaterMvp_ = glGetUniformLocation(waterProg_, "uMVP");
  uWaterCam_ = glGetUniformLocation(waterProg_, "uCam");
  uWaterTime_ = glGetUniformLocation(waterProg_, "uTime");
  uWaterFog_ = glGetUniformLocation(waterProg_, "uFog");
  uWaterFogColor_ = glGetUniformLocation(waterProg_, "uFogColor");
  uWaterPlayer_ = glGetUniformLocation(waterProg_, "uPlayer");
  uHudMvp_ = glGetUniformLocation(hudProg_, "uMVP");
  uHudClip_ = glGetUniformLocation(hudProg_, "uClip");
  uSkySun_ = glGetUniformLocation(skyProg_, "uSunDir");
  uSkyAspect_ = glGetUniformLocation(skyProg_, "uAspect");
  uSkyNight_ = glGetUniformLocation(skyProg_, "uNight");
  uPbrMvp_ = glGetUniformLocation(pbrProg_, "uMVP");
  uPbrModel_ = glGetUniformLocation(pbrProg_, "uModel");
  uPbrCam_ = glGetUniformLocation(pbrProg_, "uCam");
  uPbrSun_ = glGetUniformLocation(pbrProg_, "uSunDir");
  uPbrDay_ = glGetUniformLocation(pbrProg_, "uDayColor");
  uPbrFogColor_ = glGetUniformLocation(pbrProg_, "uFogColor");
  uPbrFog_ = glGetUniformLocation(pbrProg_, "uFog");
  uPbrNight_ = glGetUniformLocation(pbrProg_, "uNight");
  uPbrLightVP_ = glGetUniformLocation(pbrProg_, "uLightVP");
  uPbrNormTex_ = glGetUniformLocation(pbrProg_, "uNormTex");
  uPbrSurfTex_ = glGetUniformLocation(pbrProg_, "uSurfTex");
  uPbrShadowTex_ = glGetUniformLocation(pbrProg_, "uShadowTex");
  uPbrPaint_ = glGetUniformLocation(pbrProg_, "uPaint");
  uPbrUsePaint_ = glGetUniformLocation(pbrProg_, "uUsePaint");
  uPbrAlbedoTex_ = glGetUniformLocation(pbrProg_, "uAlbedoTex");
  uPbrAlbedoMode_ = glGetUniformLocation(pbrProg_, "uAlbedoMode");
  uShadMvp_ = glGetUniformLocation(shadowProg_, "uMVP");

  std::vector<uint8_t> bytes;
  if (!loader("tex/facade_atlas.pptex", bytes)) { error_ = "missing facade atlas"; return false; }
  if (!loadTexture(bytes, &facadeTex_)) return false;
  bytes.clear();
  if (!loader("tex/car_atlas.pptex", bytes)) { error_ = "missing car atlas"; return false; }
  if (!loadTexture(bytes, &carTex_)) return false;
  bytes.clear();
  if (!loader("tex/tree.pptex", bytes)) { error_ = "missing tree sprite"; return false; }
  if (!loadTexture(bytes, &treeTex_)) return false;
  bytes.clear();
  if (!loader("tex/actor_atlas.pptex", bytes)) { error_ = "missing actor atlas"; return false; }
  if (!loadTexture(bytes, &actorTex_)) return false;
  if (loader("tex/asphalt_albedo.png", bytes)) loadTexture(bytes, &asphaltTex_, true);
  if (loader("tex/asphalt_normal.png", bytes)) loadTexture(bytes, &asphaltNormTex_, true);
  if (loader("tex/grass_albedo.png", bytes)) loadTexture(bytes, &grassTex_, true);
  if (loader("tex/foliage_albedo.png", bytes)) loadTexture(bytes, &foliageTex_, true);
  if (loader("tex/monument_stone_albedo.png", bytes)) loadTexture(bytes, &monumentTex_, true);
  if (loader("tex/glass_facade_albedo.png", bytes)) loadTexture(bytes, &glassFacadeTex_, true);
  if (loader("tex/human_diffuse.png", bytes)) loadTexture(bytes, &humanTex_, true);
  if (loader("human_real.ppmesh", bytes)) charRig_.loadRealMesh(bytes.data(), bytes.size());
  if (loader("tex/human_pack_atlas.png", bytes)) loadTexture(bytes, &humanPackTex_, true);
  if (loader("human_pack.pppack", bytes)) charRig_.loadRealPack(bytes.data(), bytes.size());
  if (loader("tex/vehicle_pack_atlas.png", bytes)) loadTexture(bytes, &vehPackTex_, true);
  if (loader("vehicle_pack.pppack", bytes) && bytes.size() >= 12 && std::memcmp(bytes.data(), "PPPK0001", 8) == 0) {
    size_t off = 8;
    uint32_t cnt = 0;
    std::memcpy(&cnt, bytes.data() + off, 4);
    off += 4;
    if (cnt > 0 && cnt <= 256) {
      vehPackGpu_.resize(cnt);
      for (uint32_t m = 0; m < cnt; m++) {
        if (off + 4 > bytes.size()) { vehPackGpu_.clear(); break; }
        uint32_t lc = 0;
        std::memcpy(&lc, bytes.data() + off, 4);
        off += 4;
        for (uint32_t l = 0; l < lc; l++) {
          if (off + 8 > bytes.size()) { vehPackGpu_.clear(); break; }
          uint32_t vc = 0, ic = 0;
          std::memcpy(&vc, bytes.data() + off, 4);
          std::memcpy(&ic, bytes.data() + off + 4, 4);
          off += 8;
          const size_t vbytes = static_cast<size_t>(vc) * 36;
          const size_t ibytes = static_cast<size_t>(ic) * 2;
          if (off + vbytes + ibytes > bytes.size()) { vehPackGpu_.clear(); break; }
          if (l < 3) {
            MeshData md;
            md.vertices.resize(vc);
            for (uint32_t i = 0; i < vc; i++) {
              float f[8];
              std::memcpy(f, bytes.data() + off + i * 36, 32);
              const bool lowTire = (f[1] < 0.34f);
              md.vertices[i] = {f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7],
                                1.0f, 1.0f, 1.0f,
                                lowTire ? 0.62f : 0.08f,
                                lowTire ? 0.08f : 0.42f, 1.0f, 0.0f};
            }
            md.indices.resize(ic);
            for (uint32_t i = 0; i < ic; i++) {
              uint16_t idx = 0;
              std::memcpy(&idx, bytes.data() + off + vbytes + i * 2, 2);
              md.indices[i] = idx;
            }
            uploadGpuMesh(md, &vehPackGpu_[m][l]);
          }
          off += vbytes + ibytes;
        }
      }
    }
  }

  glGenBuffers(1, &groundVbo_);
  glGenBuffers(1, &fullVbo_);
  glGenBuffers(1, &hudVbo_);
  glGenBuffers(1, &minimapVbo_);
  glGenBuffers(1, &shadowVbo_);
  glGenBuffers(1, &charVbo_);
  glGenBuffers(1, &charIbo_);

  // Generate & upload procedural PBR normal + surface detail maps (256x256).
  PbrTextureMaps pbrMaps = generateProceduralPbrMaps(256);
  auto uploadRgbaTex = [&](const std::vector<uint8_t>& rgba, unsigned int* outTex) {
    glGenTextures(1, outTex);
    glBindTexture(GL_TEXTURE_2D, *outTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pbrMaps.size, pbrMaps.size, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  };
  uploadRgbaTex(pbrMaps.normalRGBA, &pbrNormTex_);
  uploadRgbaTex(pbrMaps.surfaceRGBA, &pbrSurfTex_);
  if (loader("tex/pbr_surface.png", bytes)) loadTexture(bytes, &pbrSurfTex_, true);

  // 1024x1024 Real-Time Directional Sun Shadow Map FBO
  glGenTextures(1, &shadowDepthTex_);
  glBindTexture(GL_TEXTURE_2D, shadowDepthTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 2048, 2048, 0,
               GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &shadowFbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowDepthTex_, 0);
  {
    GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
  }
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glDeleteFramebuffers(1, &shadowFbo_);
    shadowFbo_ = 0;
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  // Build 3D Vehicle, Character Rig, and Environment Prop LOD0-3 libraries.
  vehLib_.buildAll();
  charRig_.build();
  envLib_.buildAll();
  uploadPbrLibraries();

  const float groundQuad[3 * 4] = {
      -4500.0f, 0.0f, -4500.0f,
       4500.0f, 0.0f, -4500.0f,
       4500.0f, 0.0f,  4500.0f,
      -4500.0f, 0.0f,  4500.0f,
  };
  glBindBuffer(GL_ARRAY_BUFFER, groundVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(groundQuad), groundQuad, GL_STATIC_DRAW);

  const float fullQuad[8] = {-1, -1, 1, -1, 1, 1, -1, 1};
  glBindBuffer(GL_ARRAY_BUFFER, fullVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(fullQuad), fullQuad, GL_STATIC_DRAW);

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_CULL_FACE);
  return true;
}

void Renderer::shutdown() {
  for (auto& kv : chunks_) {
    if (kv.second.vbo) glDeleteBuffers(1, &kv.second.vbo);
  }
  chunks_.clear();
  if (roadVbo_) glDeleteBuffers(1, &roadVbo_);
  if (waterVbo_) glDeleteBuffers(1, &waterVbo_);
  if (groundVbo_) glDeleteBuffers(1, &groundVbo_);
  if (fullVbo_) glDeleteBuffers(1, &fullVbo_);
  for (auto& v : vehGpu_) {
    for (int l = 0; l < LOD_COUNT; l++) {
      deleteGpuMesh(&v.body[l]);
      deleteGpuMesh(&v.wheel[l]);
    }
  }
  vehGpu_.clear();
  for (int p = 0; p < PROP_COUNT; p++) {
    for (int l = 0; l < LOD_COUNT; l++) deleteGpuMesh(&propGpu_[p][l]);
  }
  for (int l = 0; l < LOD_COUNT; l++) deleteGpuMesh(&airplaneGpu_[l]);
  for (auto& lm : landmarkGpu_) {
    for (int l = 0; l < LOD_COUNT; l++) deleteGpuMesh(&lm[l]);
  }
  landmarkGpu_.clear();
  deleteGpuMesh(&powerLinesGpu_);
  deleteGpuMesh(&bridgesGpu_);
  if (charVbo_) glDeleteBuffers(1, &charVbo_);
  if (charIbo_) glDeleteBuffers(1, &charIbo_);
  if (hudVbo_) glDeleteBuffers(1, &hudVbo_);
  if (minimapVbo_) glDeleteBuffers(1, &minimapVbo_);
  if (shadowVbo_) glDeleteBuffers(1, &shadowVbo_);
  if (facadeTex_) glDeleteTextures(1, &facadeTex_);
  if (carTex_) glDeleteTextures(1, &carTex_);
  if (treeTex_) glDeleteTextures(1, &treeTex_);
  if (actorTex_) glDeleteTextures(1, &actorTex_);
  if (asphaltTex_) glDeleteTextures(1, &asphaltTex_);
  if (asphaltNormTex_) glDeleteTextures(1, &asphaltNormTex_);
  if (grassTex_) glDeleteTextures(1, &grassTex_);
  if (foliageTex_) glDeleteTextures(1, &foliageTex_);
  if (monumentTex_) glDeleteTextures(1, &monumentTex_);
  if (glassFacadeTex_) glDeleteTextures(1, &glassFacadeTex_);
  if (humanTex_) glDeleteTextures(1, &humanTex_);
  if (humanPackTex_) glDeleteTextures(1, &humanPackTex_);
  if (vehPackTex_) glDeleteTextures(1, &vehPackTex_);
  for (auto& vp : vehPackGpu_) {
    for (int l = 0; l < 3; l++) deleteGpuMesh(&vp[l]);
  }
  vehPackGpu_.clear();
  if (pbrNormTex_) glDeleteTextures(1, &pbrNormTex_);
  if (pbrSurfTex_) glDeleteTextures(1, &pbrSurfTex_);
  if (shadowDepthTex_) glDeleteTextures(1, &shadowDepthTex_);
  if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
  shadowDepthTex_ = shadowFbo_ = 0;
  roadVbo_ = waterVbo_ = groundVbo_ = fullVbo_ = hudVbo_ = minimapVbo_ = 0;
  shadowVbo_ = charVbo_ = charIbo_ = 0;
  facadeTex_ = carTex_ = treeTex_ = actorTex_ = pbrNormTex_ = pbrSurfTex_ = 0;
}

void Renderer::resize(int width, int height) {
  width_ = width > 0 ? width : 1;
  height_ = height > 0 ? height : 1;
}

// --------------------------------------------------------- static meshes ----

bool Renderer::buildStaticGeometry(const Game& game) {
  const MapData& map = game.map;

  // Spatial grid of road segments for fast overlap / intersection clipping.
  struct RoadSegRef {
    float ax, az, bx, bz, half;
    uint8_t cls;
    uint32_t roadIdx;
  };
  std::vector<RoadSegRef> allSegs;
  allSegs.reserve(map.roadPts.size());
  constexpr float kCellSize = 40.0f;
  constexpr int kGridW = 220;  // covers [-4400..+4400]
  constexpr int kGridHalf = kGridW / 2;
  std::vector<std::vector<uint32_t>> segGrid(kGridW * kGridW);

  for (size_t ri = 0; ri < map.roads.size(); ri++) {
    const Road& rd = map.roads[ri];
    const float half = map.roadWidth(rd.cls) * 0.5f;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      if (std::hypot(b.x - a.x, b.z - a.z) < 0.3f) continue;
      uint32_t sIdx = static_cast<uint32_t>(allSegs.size());
      allSegs.push_back({a.x, a.z, b.x, b.z, half, rd.cls, static_cast<uint32_t>(ri)});
      float minX = std::min(a.x, b.x) - half - 4.0f;
      float maxX = std::max(a.x, b.x) + half + 4.0f;
      float minZ = std::min(a.z, b.z) - half - 4.0f;
      float maxZ = std::max(a.z, b.z) + half + 4.0f;
      int gx0 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(minX / kCellSize)) + kGridHalf));
      int gx1 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(maxX / kCellSize)) + kGridHalf));
      int gz0 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(minZ / kCellSize)) + kGridHalf));
      int gz1 = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(maxZ / kCellSize)) + kGridHalf));
      for (int gz = gz0; gz <= gz1; gz++) {
        for (int gx = gx0; gx <= gx1; gx++) {
          segGrid[gz * kGridW + gx].push_back(sIdx);
        }
      }
    }
  }

  auto overlapsOtherRoad = [&](float x, float z, uint32_t selfRi, int maxCls, float pad) -> bool {
    int gx = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(x / kCellSize)) + kGridHalf));
    int gz = std::max(0, std::min(kGridW - 1, static_cast<int>(std::floor(z / kCellSize)) + kGridHalf));
    for (uint32_t sIdx : segGrid[gz * kGridW + gx]) {
      const RoadSegRef& seg = allSegs[sIdx];
      if (seg.roadIdx == selfRi || seg.cls > maxCls) continue;
      float vx = seg.bx - seg.ax, vz = seg.bz - seg.az;
      float len2 = vx * vx + vz * vz;
      if (len2 < 0.01f) continue;
      float t = ((x - seg.ax) * vx + (z - seg.az) * vz) / len2;
      t = std::max(0.0f, std::min(1.0f, t));
      float cx = seg.ax + vx * t, cz = seg.az + vz * t;
      float r = seg.half + pad;
      float dx = x - cx, dz = z - cz;
      if (dx * dx + dz * dz < r * r) return true;
    }
    return false;
  };

  // Roads as layered ribbons (eliminates Z-fighting & overlapping intersection markings/sidewalks).
  Mesh roads;
  for (size_t ri = 0; ri < map.roads.size(); ri++) {
    const Road& rd = map.roads[ri];
    const float half = map.roadWidth(rd.cls) * 0.5f;
    const V3 tint = roadTint(rd.cls);
    const float y = 0.044f + static_cast<float>(ROAD_FOOT - std::min<int>(rd.cls, ROAD_FOOT)) * 0.0045f +
                    static_cast<float>(ri % 7) * 0.0003f;

    // Smooth asphalt corner/junction discs at road vertices
    for (uint32_t k = 0; k < rd.ptCount; k++) {
      const RoadPt& pt = map.roadPts[rd.firstPt + k];
      constexpr int kSegs = 10;
      for (int s = 0; s < kSegs; s++) {
        float a0 = 6.2831853f * s / kSegs;
        float a1 = 6.2831853f * (s + 1) / kSegs;
        roads.tri(pt.x, y, pt.z, -1, -1,
                  pt.x + std::cos(a0) * half, y, pt.z + std::sin(a0) * half, -1, -1,
                  pt.x + std::cos(a1) * half, y, pt.z + std::sin(a1) * half, -1, -1,
                  tint.x, tint.y, tint.z);
      }
    }

    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      float dx = b.x - a.x, dz = b.z - a.z;
      const float len = std::hypot(dx, dz);
      if (len < 0.3f) continue;
      dx /= len; dz /= len;
      const float nx = -dz * half, nz = dx * half;
      const float ux = nx / half, uz = nz / half;
      roads.tri(a.x + nx, y, a.z + nz, -1, -1, a.x - nx, y, a.z - nz, -1, -1,
                b.x - nx, y, b.z - nz, -1, -1, tint.x, tint.y, tint.z);
      roads.tri(a.x + nx, y, a.z + nz, -1, -1, b.x - nx, y, b.z - nz, -1, -1,
                b.x + nx, y, b.z + nz, -1, -1, tint.x, tint.y, tint.z);

      // Raised 3D sidewalks & curbs (clipped at intersecting roads so concrete never crosses asphalt)
      if (rd.cls <= ROAD_RESIDENTIAL) {
        const float swW = 1.45f;
        const float swH = 0.14f;
        const float chunkStep = 5.5f;
        for (float s = 0.0f; s < len; s += chunkStep) {
          const float s0 = s, s1 = std::min(len, s + chunkStep);
          const float ax0 = a.x + dx * s0, az0 = a.z + dz * s0;
          const float bx0 = a.x + dx * s1, bz0 = a.z + dz * s1;
          const float mx = 0.5f * (ax0 + bx0), mz = 0.5f * (az0 + bz0);
          for (float side : {-1.0f, 1.0f}) {
            const float ox0 = (half + 0.02f) * side;
            const float ox1 = (half + swW) * side;
            const float chkX = mx + ux * ((half + swW * 0.5f) * side);
            const float chkZ = mz + uz * ((half + swW * 0.5f) * side);
            if (overlapsOtherRoad(chkX, chkZ, static_cast<uint32_t>(ri), ROAD_FOOT, 0.35f)) continue;
            V3 swCol = {0.52f, 0.51f, 0.48f};
            V3 curbCol = {0.42f, 0.42f, 0.40f};
            roads.tri(ax0 + ux * ox0, y, az0 + uz * ox0, -1, -1,
                      bx0 + ux * ox0, y, bz0 + uz * ox0, -1, -1,
                      bx0 + ux * ox0, y + swH, bz0 + uz * ox0, -1, -1,
                      curbCol.x, curbCol.y, curbCol.z);
            roads.tri(ax0 + ux * ox0, y, az0 + uz * ox0, -1, -1,
                      bx0 + ux * ox0, y + swH, bz0 + uz * ox0, -1, -1,
                      ax0 + ux * ox0, y + swH, az0 + uz * ox0, -1, -1,
                      curbCol.x, curbCol.y, curbCol.z);
            roads.tri(ax0 + ux * ox0, y + swH, az0 + uz * ox0, -1, -1,
                      bx0 + ux * ox0, y + swH, bz0 + uz * ox0, -1, -1,
                      bx0 + ux * ox1, y + swH, bz0 + uz * ox1, -1, -1,
                      swCol.x, swCol.y, swCol.z);
            roads.tri(ax0 + ux * ox0, y + swH, az0 + uz * ox0, -1, -1,
                      bx0 + ux * ox1, y + swH, bz0 + uz * ox1, -1, -1,
                      ax0 + ux * ox1, y + swH, az0 + uz * ox1, -1, -1,
                      swCol.x, swCol.y, swCol.z);
          }
        }
      }

      // Double yellow center lines + dashed white lane dividers (clipped at equal/higher priority crossings)
      const float markY = y + 0.003f;
      if (rd.cls <= ROAD_PRIMARY) {
        const float markStep = 5.0f;
        for (float s = 0.0f; s < len; s += markStep) {
          const float s0 = s, s1 = std::min(len, s + markStep);
          const float x0 = a.x + dx * s0, z0 = a.z + dz * s0;
          const float x1 = a.x + dx * s1, z1 = a.z + dz * s1;
          const float mx = 0.5f * (x0 + x1), mz = 0.5f * (z0 + z1);
          if (overlapsOtherRoad(mx, mz, static_cast<uint32_t>(ri), rd.cls, 0.8f)) continue;
          for (float off : {-0.22f, 0.22f}) {
            const float lw = 0.11f;
            const float ox0 = off - lw, ox1 = off + lw;
            roads.tri(x0 + ux * ox0, markY, z0 + uz * ox0, -1, -1,
                      x1 + ux * ox0, markY, z1 + uz * ox0, -1, -1,
                      x1 + ux * ox1, markY, z1 + uz * ox1, -1, -1,
                      0.92f, 0.74f, 0.16f);
            roads.tri(x0 + ux * ox0, markY, z0 + uz * ox0, -1, -1,
                      x1 + ux * ox1, markY, z1 + uz * ox1, -1, -1,
                      x0 + ux * ox1, markY, z0 + uz * ox1, -1, -1,
                      0.92f, 0.74f, 0.16f);
          }
        }
        const float laneOff = half * 0.50f;
        const float dashStep = 9.0f;
        for (float s = 0; s < len; s += dashStep) {
          const float s0 = s, s1 = std::min(len, s + 3.4f);
          const float x0 = a.x + dx * s0, z0 = a.z + dz * s0;
          const float x1 = a.x + dx * s1, z1 = a.z + dz * s1;
          const float mx = 0.5f * (x0 + x1), mz = 0.5f * (z0 + z1);
          if (overlapsOtherRoad(mx, mz, static_cast<uint32_t>(ri), rd.cls, 0.8f)) continue;
          for (float side : {-1.0f, 1.0f}) {
            const float lo = side * laneOff - 0.10f;
            const float hi = side * laneOff + 0.10f;
            roads.tri(x0 + ux * lo, markY, z0 + uz * lo, -1, -1,
                      x1 + ux * lo, markY, z1 + uz * lo, -1, -1,
                      x1 + ux * hi, markY, z1 + uz * hi, -1, -1,
                      0.90f, 0.90f, 0.88f);
            roads.tri(x0 + ux * lo, markY, z0 + uz * lo, -1, -1,
                      x1 + ux * hi, markY, z1 + uz * hi, -1, -1,
                      x0 + ux * hi, markY, z0 + uz * hi, -1, -1,
                      0.90f, 0.90f, 0.88f);
          }
        }
      } else if (rd.cls <= ROAD_TERTIARY) {
        const float dashStep = 9.0f;
        for (float s = 0; s < len; s += dashStep) {
          const float s0 = s, s1 = std::min(len, s + 3.4f);
          const float x0 = a.x + dx * s0, z0 = a.z + dz * s0;
          const float x1 = a.x + dx * s1, z1 = a.z + dz * s1;
          const float mx = 0.5f * (x0 + x1), mz = 0.5f * (z0 + z1);
          if (overlapsOtherRoad(mx, mz, static_cast<uint32_t>(ri), rd.cls, 0.8f)) continue;
          const float w = 0.16f;
          roads.tri(x0 - ux * w, markY, z0 - uz * w, -1, -1,
                    x1 - ux * w, markY, z1 - uz * w, -1, -1,
                    x1 + ux * w, markY, z1 + uz * w, -1, -1,
                    0.88f, 0.86f, 0.78f);
          roads.tri(x0 - ux * w, markY, z0 - uz * w, -1, -1,
                    x1 + ux * w, markY, z1 + uz * w, -1, -1,
                    x0 + ux * w, markY, z0 + uz * w, -1, -1,
                    0.88f, 0.86f, 0.78f);
        }
      }
    }
  }
  roadVerts_ = static_cast<int>(roads.vertCount());
  glGenBuffers(1, &roadVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, roadVbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(roads.v.size() * sizeof(float)),
               roads.v.data(), GL_STATIC_DRAW);

  // Water polygons.
  Mesh water;
  std::vector<float> px, pz;
  for (const WaterPoly& w : map.waters) {
    px.clear();
    pz.clear();
    for (uint32_t k = 0; k < w.ptCount; k++) {
      px.push_back(map.waterPts[w.firstPt + k].x);
      pz.push_back(map.waterPts[w.firstPt + k].z);
    }
    std::vector<int> tris;
    triangulate(px, pz, &tris);
    for (size_t t = 0; t + 2 < tris.size(); t += 3) {
      for (int c = 0; c < 3; c++) {
        const int i = tris[t + c];
        water.vert(px[i], 0.10f, pz[i], 0, 0, 1, 1, 1);
      }
    }
  }
  waterVerts_ = static_cast<int>(water.vertCount());
  glGenBuffers(1, &waterVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, waterVbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(water.v.size() * sizeof(float)),
               water.v.data(), GL_STATIC_DRAW);

  // Minimap: GTA V-style NW Mountain Zone + water polygons + buildings + road ribbons.
  // Drawn first so roads/water sit cleanly on top.
  std::vector<float> mm;
  auto push = [&](float x, float y, float r, float g, float b, float a) {
    mm.push_back(x); mm.push_back(y);
    mm.push_back(r); mm.push_back(g); mm.push_back(b); mm.push_back(a);
  };
  // NW Mountain Range contour discs on the map (GTA V Mount Chiliad style)
  {
    struct MtnDisc { float x, z, r, cr, cg, cb; };
    static const MtnDisc kMtnDiscs[] = {
        {-3340.0f, -3500.0f, 620.0f, 0.16f, 0.30f, 0.16f},
        {-3100.0f, -3720.0f, 520.0f, 0.18f, 0.34f, 0.17f},
        {-3560.0f, -3300.0f, 480.0f, 0.18f, 0.34f, 0.17f},
        {-3340.0f, -3500.0f, 360.0f, 0.28f, 0.44f, 0.22f},
        {-3340.0f, -3500.0f, 180.0f, 0.44f, 0.52f, 0.30f},
    };
    for (const auto& md : kMtnDiscs) {
      const int segs = 24;
      for (int i = 0; i < segs; i++) {
        const float a0 = 6.2831853f * i / segs;
        const float a1 = 6.2831853f * (i + 1) / segs;
        push(md.x, md.z, md.cr, md.cg, md.cb, 0.92f);
        push(md.x + std::cos(a0) * md.r, md.z + std::sin(a0) * md.r, md.cr, md.cg, md.cb, 0.92f);
        push(md.x + std::cos(a1) * md.r, md.z + std::sin(a1) * md.r, md.cr, md.cg, md.cb, 0.92f);
      }
    }
  }

  for (const WaterPoly& w : map.waters) {
    px.clear();
    pz.clear();
    for (uint32_t k = 0; k < w.ptCount; k++) {
      px.push_back(map.waterPts[w.firstPt + k].x);
      pz.push_back(map.waterPts[w.firstPt + k].z);
    }
    std::vector<int> tris;
    triangulate(px, pz, &tris);
    for (size_t t = 0; t + 2 < tris.size(); t += 3) {
      for (int c = 0; c < 3; c++) {
        const int i = tris[t + c];
        push(px[i], pz[i], 0.14f, 0.34f, 0.54f, 0.95f);
      }
    }
  }
  // Google Maps style building footprints on minimap & full map
  for (const Building& b : map.buildings) {
    if (b.ptCount < 3) continue;
    px.clear();
    pz.clear();
    for (uint32_t k = 0; k < b.ptCount; k++) {
      px.push_back(map.buildPts[b.firstPt + k].x);
      pz.push_back(map.buildPts[b.firstPt + k].z);
    }
    std::vector<int> tris;
    triangulate(px, pz, &tris);
    float br = 0.24f, bg = 0.27f, bb = 0.32f;
    if (b.kind == BLD_TEMPLE) { br = 0.65f; bg = 0.54f; bb = 0.22f; }
    else if (b.height > 45.0f) { br = 0.30f; bg = 0.42f; bb = 0.58f; }
    else if (b.height > 18.0f) { br = 0.28f; bg = 0.33f; bb = 0.40f; }
    for (size_t t = 0; t + 2 < tris.size(); t += 3) {
      for (int c = 0; c < 3; c++) {
        const int i = tris[t + c];
        push(px[i], pz[i], br, bg, bb, 0.90f);
      }
    }
  }
  for (const Road& rd : map.roads) {
    const float half = std::max(map.roadWidth(rd.cls) * 0.5f, 3.0f);
    V3 tint = roadTint(rd.cls);
    if (rd.cls <= ROAD_PRIMARY) tint = {0.95f, 0.78f, 0.35f};
    else if (rd.cls <= ROAD_TERTIARY) tint = {0.80f, 0.72f, 0.55f};
    else tint = {0.55f, 0.58f, 0.62f};
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      float dx = b.x - a.x, dz = b.z - a.z;
      const float len = std::hypot(dx, dz);
      if (len < 0.3f) continue;
      dx /= len; dz /= len;
      const float nx = -dz * half, nz = dx * half;
      push(a.x + nx, a.z + nz, tint.x, tint.y, tint.z, 1);
      push(a.x - nx, a.z - nz, tint.x, tint.y, tint.z, 1);
      push(b.x - nx, b.z - nz, tint.x, tint.y, tint.z, 1);
      push(a.x + nx, a.z + nz, tint.x, tint.y, tint.z, 1);
      push(b.x - nx, b.z - nz, tint.x, tint.y, tint.z, 1);
      push(b.x + nx, b.z + nz, tint.x, tint.y, tint.z, 1);
    }
  }
  minimapVerts_ = static_cast<int>(mm.size() / 6);
  glBindBuffer(GL_ARRAY_BUFFER, minimapVbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mm.size() * sizeof(float)),
               mm.data(), GL_STATIC_DRAW);
  return true;
}

bool Renderer::buildChunk(const MapData& map, int cx, int cz, Chunk* out) {
  Mesh mesh;
  int count = 0;
  const float cell = map.grid.cellSize();
  out->x = map.grid.originX() + (cx + 0.5f) * cell;
  out->z = map.grid.originZ() + (cz + 0.5f) * cell;

  std::vector<float> px, pz;
  map.grid.forEachInCell(cx, cz, [&](uint32_t index) {
    const Building& b = map.buildings[index];
    const uint32_t n = b.ptCount;
    if (n < 3) return;
    px.clear();
    pz.clear();

    float cxs = 0, czs = 0;
    for (uint32_t k = 0; k < n; k++) {
      const RoadPt& p = map.buildPts[b.firstPt + k];
      px.push_back(p.x);
      pz.push_back(p.z);
      cxs += p.x;
      czs += p.z;
    }
    cxs /= n;
    czs /= n;

    // Pick a facade module from the building's kind, height and a stable hash,
    // so a street mixes shophouses, apartments and office towers.
    uint32_t hh = index * 2654435761u;
    hh ^= hh >> 13;
    hh *= 2246822519u;
    hh ^= hh >> 15;
    int tile;
    if (b.kind == BLD_TEMPLE) {
      tile = 5;
    } else if (b.kind == BLD_INDUSTRIAL) {
      tile = 7;
    } else if (b.height > 45.0f) {
      tile = (hh & 1u) ? 6 : 2;
    } else if (b.height > 20.0f) {
      tile = (hh & 1u) ? 2 : 1;
    } else if (b.kind == BLD_SHOP || b.kind == BLD_MARKET) {
      tile = ((hh >> 3) & 1u) ? 3 : 0;
    } else {
      tile = static_cast<int>((hh >> 5) % 3u);
      tile = tile == 0 ? 4 : (tile == 1 ? 1 : 0);
    }
    // Compute footprint area for realistic height & typology variation.
    float area2 = 0.0f;
    for (uint32_t k = 0; k < n; k++) {
      const uint32_t k2 = (k + 1) % n;
      area2 += px[k] * pz[k2] - px[k2] * pz[k];
    }
    const float footprintArea = std::fabs(area2) * 0.5f;
    const float cbdDist = std::hypot(cxs, czs);
    const bool inCBD = (cbdDist < 1850.0f);

    float height = b.height;
    // Unlabeled OSM buildings default to 10.0m: give authentic Phnom Penh small/mid/tall variety.
    if (b.kind == BLD_OTHER && std::fabs(height - 10.0f) < 0.05f) {
      const uint32_t hv = (hh >> 9) & 1023u;
      if (footprintArea < 110.0f) {
        height = 4.2f + (hv % 6) * 1.15f;                  // 1-3 story houses/shophouses
      } else if (footprintArea < 420.0f) {
        height = (inCBD ? 9.5f : 7.0f) + (hv % 8) * 1.65f;  // 3-6 story Khmer shophouses
      } else if (inCBD && (hv % 7u) == 0u) {
        height = 28.0f + (hv % 12) * 4.5f;                  // 9-25 story CBD / BKK1 towers
      } else {
        height = 11.0f + (hv % 7) * 2.2f;                   // 3-8 story mid-rises
      }
    }

    const float shadeBase = blockTint(index);
    const bool isTemple = b.kind == BLD_TEMPLE;
    const bool isShop = b.kind == BLD_SHOP || b.kind == BLD_MARKET;
    const bool isHighRise = height > 42.0f;

    // Authentic Phnom Penh per-building RGB palette (shophouses, colonial ochre, glass towers).
    V3 wallCol = {0.92f, 0.88f, 0.80f};
    V3 trimCol = {0.94f, 0.92f, 0.88f};
    V3 roofCol = {0.72f, 0.72f, 0.74f};
    if (isTemple) {
      wallCol = {0.96f, 0.92f, 0.80f};
      trimCol = {0.98f, 0.84f, 0.34f};
      roofCol = {1.00f, 0.82f, 0.24f};
    } else if (b.kind == BLD_GOVERNMENT || b.kind == BLD_SCHOOL) {
      wallCol = ((hh >> 4) & 1u) ? V3{0.95f, 0.80f, 0.44f} : V3{0.94f, 0.88f, 0.72f};
      trimCol = {0.96f, 0.95f, 0.92f};
      roofCol = {0.78f, 0.32f, 0.20f};
    } else if (b.kind == BLD_INDUSTRIAL || b.kind == BLD_MARKET) {
      wallCol = {0.78f, 0.79f, 0.80f};
      trimCol = {0.66f, 0.68f, 0.72f};
      roofCol = ((hh >> 4) & 1u) ? V3{0.22f, 0.44f, 0.74f} : V3{0.70f, 0.26f, 0.22f};
    } else if (isHighRise) {
      static const V3 kGlassPal[] = {
          {0.52f, 0.76f, 0.95f},  // Sky blue glass (Vattanac / Canadia)
          {0.44f, 0.74f, 0.72f},  // Emerald teal glass (Koh Pich)
          {0.90f, 0.80f, 0.58f},  // Champagne gold glass (Gold Tower / Peak)
          {0.46f, 0.58f, 0.74f},  // Slate steel-blue (Chip Mong / GIA)
          {0.86f, 0.90f, 0.94f},  // Silver-white modern
          {0.76f, 0.64f, 0.52f},  // Warm bronze glass
      };
      wallCol = kGlassPal[(hh >> 11) % 6u];
      trimCol = {wallCol.x * 0.82f, wallCol.y * 0.84f, wallCol.z * 0.88f};
      roofCol = {0.32f, 0.36f, 0.42f};
    } else {
      static const V3 kKhmerWallPal[] = {
          {0.96f, 0.91f, 0.78f},  // Warm cream
          {0.97f, 0.86f, 0.56f},  // Khmer pastel yellow / ochre
          {0.95f, 0.75f, 0.62f},  // Soft peach / salmon
          {0.76f, 0.90f, 0.78f},  // Mint green
          {0.74f, 0.86f, 0.96f},  // Pastel sky blue
          {0.95f, 0.95f, 0.94f},  // Crisp white
          {0.88f, 0.68f, 0.56f},  // Warm terracotta stucco
          {0.84f, 0.84f, 0.90f},  // Light lavender gray
          {0.90f, 0.82f, 0.66f},  // Sandstone beige
          {0.93f, 0.77f, 0.50f},  // Coral ochre
      };
      wallCol = kKhmerWallPal[(hh >> 11) % 10u];
      trimCol = {0.94f, 0.92f, 0.88f};
      const uint32_t rp = (hh >> 15) % 5u;
      if (rp == 0u || rp == 1u) roofCol = {0.76f, 0.30f, 0.20f};       // Terracotta tile
      else if (rp == 2u) roofCol = {0.24f, 0.44f, 0.72f};              // Blue zinc roof
      else if (rp == 3u) roofCol = {0.22f, 0.54f, 0.40f};              // Green zinc roof
      else roofCol = {0.72f, 0.73f, 0.75f};                            // Concrete roof
    }

    // Atlas is 8 columns x 2 rows: row 0 = facade modules, row 1 = materials.
    auto tileUV = [](int t, float* u0, float* v0, float* u1, float* v1) {
      const int col = t & 7;
      *u0 = col * 0.125f + 0.0016f;
      *u1 = (col + 1) * 0.125f - 0.0016f;
      if (t < 8) {
        *v0 = 0.5016f;
        *v1 = 0.9984f;
      } else {
        *v0 = 0.0016f;
        *v1 = 0.4984f;
      }
    };
    const int kConcrete = 8, kTrim = 9, kGold = 10, kRoof = 11, kGlass = 12,
              kMetal = 13;

    // Vertical wall face pushed `off` metres along the outward normal.
    auto faceC = [&](float wx0, float wz0, float wx1, float wz1, float y0, float y1,
                     float nx, float nz, float off, int t, float lt, const V3& col) {
      float u0, v0, u1, v1;
      tileUV(t, &u0, &v0, &u1, &v1);
      const float ax0 = wx0 + nx * off, az0 = wz0 + nz * off;
      const float ax1 = wx1 + nx * off, az1 = wz1 + nz * off;
      const float r = lt * col.x, g = lt * col.y, b = lt * col.z;
      mesh.tri(ax0, y0, az0, u0, v0, ax1, y0, az1, u1, v0, ax1, y1, az1, u1, v1, r, g, b);
      mesh.tri(ax0, y0, az0, u0, v0, ax1, y1, az1, u1, v1, ax0, y1, az0, u0, v1, r, g, b);
    };
    auto face = [&](float wx0, float wz0, float wx1, float wz1, float y0, float y1,
                    float nx, float nz, float off, int t, float lt) {
      faceC(wx0, wz0, wx1, wz1, y0, y1, nx, nz, off, t, lt,
            t == kTrim ? trimCol : (t == kGold ? V3{1.0f, 0.84f, 0.28f} : wallCol));
    };
    // Horizontal strip from the wall plane out to `off` at height y.
    auto ledge = [&](float wx0, float wz0, float wx1, float wz1, float y, float nx,
                     float nz, float off, int t, float lt) {
      float u0, v0, u1, v1;
      tileUV(t, &u0, &v0, &u1, &v1);
      const float au = (u0 + u1) * 0.5f, av = (v0 + v1) * 0.5f;
      const float ax1 = wx1 + nx * off, az1 = wz1 + nz * off;
      const float ax0 = wx0 + nx * off, az0 = wz0 + nz * off;
      const V3& col = (t == kGold) ? V3{1.0f, 0.84f, 0.28f} : trimCol;
      const float r = lt * col.x, g = lt * col.y, b = lt * col.z;
      mesh.tri(wx0, y, wz0, au, av, wx1, y, wz1, au, av, ax1, y, az1, au, av, r, g, b);
      mesh.tri(wx0, y, wz0, au, av, ax1, y, az1, au, av, ax0, y, az0, au, av, r, g, b);
    };
    // Horizontal quad from four world corners.
    auto cap = [&](float cx0, float cz0, float cx1, float cz1, float y, int t,
                   float lt) {
      float u0, v0, u1, v1;
      tileUV(t, &u0, &v0, &u1, &v1);
      const float au = (u0 + u1) * 0.5f, av = (v0 + v1) * 0.5f;
      const float r = lt * roofCol.x, g = lt * roofCol.y, b = lt * roofCol.z;
      mesh.tri(cx0, y, cz0, au, av, cx1, y, cz0, au, av, cx1, y, cz1, au, av, r, g, b);
      mesh.tri(cx0, y, cz0, au, av, cx1, y, cz1, au, av, cx0, y, cz1, au, av, r, g, b);
    };

    const int floors = isHighRise
        ? static_cast<int>(clampf(std::floor(height / 4.2f + 0.5f), 12.0f, 32.0f))
        : static_cast<int>(clampf(std::floor(height / 3.2f + 0.5f), 1.0f, 16.0f));
    const float fh = height / floors;
    const float lightTop = (0.78f + 0.22f * kSun.y) * shadeBase;
    const float baseLight = (0.62f + 0.38f * std::max(0.0f, kSun.x)) * shadeBase;
    const float lightDown = 0.30f * shadeBase;

    for (uint32_t k = 0; k < n; k++) {
      const uint32_t k2 = (k + 1) % n;
      const float wx0 = px[k], wz0 = pz[k];
      const float wx1 = px[k2], wz1 = pz[k2];
      float ex = wx1 - wx0, ez = wz1 - wz0;
      const float len = std::hypot(ex, ez);
      if (len < 0.4f) continue;
      ex /= len;
      ez /= len;
      float nx = -ez, nz = ex;
      const float mx = (wx0 + wx1) * 0.5f - cxs;
      const float mz = (wz0 + wz1) * 0.5f - czs;
      if (nx * mx + nz * mz < 0) {
        nx = -nx;
        nz = -nz;
      }
      const float ndl = std::max(0.0f, nx * kSun.x + nz * kSun.z);
      const float light = (0.62f + 0.38f * ndl) * shadeBase;
      const int segs = static_cast<int>(clampf(std::ceil(len / 3.0f), 1.0f, 40.0f));

      for (int sg = 0; sg < segs; sg++) {
        const float t0 = static_cast<float>(sg) / segs;
        const float t1 = static_cast<float>(sg + 1) / segs;
        const float sx0 = wx0 + (wx1 - wx0) * t0, sz0 = wz0 + (wz1 - wz0) * t0;
        const float sx1 = wx0 + (wx1 - wx0) * t1, sz1 = wz0 + (wz1 - wz0) * t1;
        for (int f = 0; f < floors; f++) {
          const float y0 = f * fh;
          const float y1 = y0 + fh;
          const float winLo = y0 + (f == 0 ? 1.1f : 0.38f);
          const float winHi = y1 - 0.44f;
          // Flush plinth below the window band.
          face(sx0, sz0, sx1, sz1, y0, winLo, nx, nz, 0.0f, kConcrete, light * 0.90f);
          // Window band, recessed 0.18 m: real depth at every floor.
          if (winHi - winLo > 0.25f) {
            face(sx0, sz0, sx1, sz1, winLo, winHi, nx, nz, -0.18f,
                 f == 0 && isShop ? kGlass : tile, light);
          }
          // Cornice slab: the protruding edge GTA buildings all have.
          face(sx0, sz0, sx1, sz1, winHi, y1, nx, nz, 0.22f, kTrim, light * 0.84f);
          ledge(sx0, sz0, sx1, sz1, y1, nx, nz, 0.22f, kTrim, lightTop);
          ledge(sx0, sz0, sx1, sz1, winHi, nx, nz, 0.22f, kTrim, lightDown);
          if (f == 0 && isShop) {
            // Shop awning over the pavement.
            face(sx0, sz0, sx1, sz1, 3.10f, 3.55f, nx, nz, 1.85f, kTrim, light * 0.88f);
            ledge(sx0, sz0, sx1, sz1, 3.55f, nx, nz, 1.85f, kTrim, lightTop);
            ledge(sx0, sz0, sx1, sz1, 3.10f, nx, nz, 1.85f, kTrim, lightDown);
          }
        }
      }

      // Roof parapet: a real lip around every roof.
      const float ph = std::min(1.0f, std::max(0.45f, fh * 0.28f));
      face(wx0, wz0, wx1, wz1, height, height + ph, nx, nz, 0.0f, kTrim, light * 0.95f);
      ledge(wx0, wz0, wx1, wz1, height + ph, nx, nz, 0.26f, kTrim, lightTop);
      ledge(wx0, wz0, wx1, wz1, height + ph, nx, nz, -0.26f, kTrim, lightTop);
    }

    // Roof deck.
    std::vector<int> tris;
    triangulate(px, pz, &tris);
    if (!isTemple) {
      float u0, v0, u1, v1;
      tileUV(kRoof, &u0, &v0, &u1, &v1);
      for (size_t t = 0; t + 2 < tris.size(); t += 3) {
        for (int c = 0; c < 3; c++) {
          const int i = tris[t + c];
          mesh.vert(px[i], height, pz[i], (u0 + u1) * 0.5f, (v0 + v1) * 0.5f,
                    lightTop * roofCol.x, lightTop * roofCol.y, lightTop * roofCol.z);
        }
      }
    }

    // Roof clutter so the skyline is not perfectly flat.
    const uint32_t prop = (hh >> 7) & 3u;
    if (!isTemple) {
      if (prop == 0u && height > 9.0f) {
        const float r = 1.25f, th = 2.0f;
        const int sides = 8;
        for (int i = 0; i < sides; i++) {
          const float a0 = 6.2831853f * i / sides;
          const float a1 = 6.2831853f * (i + 1) / sides;
          const float am = (a0 + a1) * 0.5f;
          face(cxs + std::cos(a0) * r, czs + std::sin(a0) * r,
               cxs + std::cos(a1) * r, czs + std::sin(a1) * r, height, height + th,
               std::cos(am), std::sin(am), 0.0f, kMetal, lightTop * 0.95f);
        }
        {  // tank lid
          float u0, v0, u1, v1;
          tileUV(kMetal, &u0, &v0, &u1, &v1);
          for (int i = 0; i < sides; i++) {
            const float a0 = 6.2831853f * i / sides;
            const float a1 = 6.2831853f * (i + 1) / sides;
            mesh.tri(cxs, height + th, czs, (u0 + u1) * 0.5f, (v0 + v1) * 0.5f,
                     cxs + std::cos(a0) * r, height + th, czs + std::sin(a0) * r,
                     (u0 + u1) * 0.5f, (v0 + v1) * 0.5f,
                     cxs + std::cos(a1) * r, height + th, czs + std::sin(a1) * r,
                     (u0 + u1) * 0.5f, (v0 + v1) * 0.5f, lightTop, lightTop,
                     lightTop);
          }
        }
      } else if (prop == 1u && height > 9.0f) {
        // Two air-con / stair boxes.
        const float bw = 3.6f, bd = 3.0f, bh = 1.5f;
        const float ox = cxs + 2.0f, oz = czs - 1.5f;
        const float x0 = ox - bw * 0.5f, x1 = ox + bw * 0.5f;
        const float z0 = oz - bd * 0.5f, z1 = oz + bd * 0.5f;
        face(x0, z0, x1, z0, height, height + bh, 0, -1, 0, kMetal, baseLight * 0.92f);
        face(x1, z0, x1, z1, height, height + bh, 1, 0, 0, kMetal, baseLight * 0.75f);
        face(x1, z1, x0, z1, height, height + bh, 0, 1, 0, kMetal, baseLight * 1.02f);
        face(x0, z1, x0, z0, height, height + bh, -1, 0, 0, kMetal, baseLight * 0.80f);
        cap(x0, z0, x1, z1, height + bh, kMetal, lightTop);
      }
    }

    // Temples get stacked golden roofs and a spire.
    if (isTemple) {
      float yy = height;
      float kx = 1.0f;
      for (int tier = 0; tier < 3; tier++) {
        const float th = 1.9f;
        const float over = 0.85f - tier * 0.15f;
        for (uint32_t k = 0; k < n; k++) {
          const uint32_t k2 = (k + 1) % n;
          float ax0 = cxs + (px[k] - cxs) * kx;
          float az0 = czs + (pz[k] - czs) * kx;
          float ax1 = cxs + (px[k2] - cxs) * kx;
          float az1 = czs + (pz[k2] - czs) * kx;
          float ex = ax1 - ax0, ez = az1 - az0;
          const float len = std::hypot(ex, ez);
          if (len < 0.3f) continue;
          ex /= len;
          ez /= len;
          float nx = -ez, nz = ex;
          if (nx * (ax0 - cxs) + nz * (az0 - czs) < 0) {
            nx = -nx;
            nz = -nz;
          }
          const float ndl = std::max(0.0f, nx * kSun.x + nz * kSun.z);
          const float lt = (0.62f + 0.38f * ndl) * shadeBase;
          face(ax0, az0, ax1, az1, yy, yy + th, nx, nz, over, kGold, lt);
          ledge(ax0, az0, ax1, az1, yy + th, nx, nz, over, kGold, lightTop);
        }
        yy += th;
        kx *= 0.80f;
      }
      // Spire.
      const float sr = 0.9f;
      for (int i = 0; i < 4; i++) {
        const float a0 = 1.5707963f * i, a1 = 1.5707963f * (i + 1);
        const float am = (a0 + a1) * 0.5f;
        face(cxs + std::cos(a0) * sr, czs + std::sin(a0) * sr,
             cxs + std::cos(a1) * sr, czs + std::sin(a1) * sr, yy, yy + 4.5f,
             std::cos(am), std::sin(am), 0.0f, kGold, lightTop);
      }
    }
    count++;
  });

  out->vertices = static_cast<int>(mesh.vertCount());
  out->buildings = count;
  glGenBuffers(1, &out->vbo);
  glBindBuffer(GL_ARRAY_BUFFER, out->vbo);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.v.size() * sizeof(float)),
               mesh.v.data(), GL_STATIC_DRAW);
  return true;
}

// ------------------------------------------------------------- drawing ----

void Renderer::drawChunks(const Game& game) {
  drawnChunks_ = 0;
  drawnBuildings_ = 0;
  const MapData& map = game.map;
  if (map.grid.empty()) return;
  const float cell = map.grid.cellSize();

  int x0, z0, x1, z1;
  map.grid.cellRange(game.camX, game.camZ, kViewDistance, x0, z0, x1, z1);

  const float fx = std::sin(game.camYaw), fz = std::cos(game.camYaw);
  int builtThisFrame = 0;

  for (int cz = z0; cz <= z1; cz++) {
    for (int cx = x0; cx <= x1; cx++) {
      const float wx = map.grid.originX() + (cx + 0.5f) * cell;
      const float wz = map.grid.originZ() + (cz + 0.5f) * cell;
      const float dx = wx - game.camX, dz = wz - game.camZ;
      const float dist = std::hypot(dx, dz);
      if (dist > kViewDistance) continue;
      // Behind-camera chunks never need to be drawn.
      if (dist > cell * 1.2f && (dx * fx + dz * fz) < -cell * 0.8f) continue;

      const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
                           static_cast<uint32_t>(cz);
      auto it = chunks_.find(key);
      if (it == chunks_.end()) {
        if (builtThisFrame >= 4) continue;   // spread mesh building over frames
        Chunk c;
        if (!buildChunk(map, cx, cz, &c)) continue;
        c.lastSeen = frame_;
        it = chunks_.emplace(key, c).first;
        builtThisFrame++;
      }
      Chunk& c = it->second;
      c.lastSeen = frame_;
      if (!c.vbo || c.vertices <= 0) continue;

      glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(0));
      glEnableVertexAttribArray(1);
      glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
      glEnableVertexAttribArray(2);
      glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
      glDrawArrays(GL_TRIANGLES, 0, c.vertices);
      drawnChunks_++;
      drawnBuildings_ += c.buildings;
    }
  }

  // Drop chunks that have not been seen for a while.
  if (chunks_.size() > 700) {
    for (auto it = chunks_.begin(); it != chunks_.end();) {
      if (frame_ - it->second.lastSeen > 240) {
        if (it->second.vbo) glDeleteBuffers(1, &it->second.vbo);
        it = chunks_.erase(it);
      } else {
        ++it;
      }
    }
  }
}

namespace {
CarUv asCarUv(const ActorUv& a) { return {a.u0, a.u1, a.v0, a.v1}; }
}  // namespace

void Renderer::uploadGpuMesh(const MeshData& src, GpuMesh* out) {
  deleteGpuMesh(out);
  if (src.empty()) return;
  glGenBuffers(1, &out->vbo);
  glBindBuffer(GL_ARRAY_BUFFER, out->vbo);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(src.vertices.size() * sizeof(VertexPBR)),
               src.vertices.data(), GL_STATIC_DRAW);
  glGenBuffers(1, &out->ibo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out->ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(src.indices.size() * sizeof(uint32_t)),
               src.indices.data(), GL_STATIC_DRAW);
  out->indexCount = static_cast<int>(src.indices.size());
}

void Renderer::deleteGpuMesh(GpuMesh* m) {
  if (m->vbo) glDeleteBuffers(1, &m->vbo);
  if (m->ibo) glDeleteBuffers(1, &m->ibo);
  m->vbo = 0;
  m->ibo = 0;
  m->indexCount = 0;
}

void Renderer::uploadPbrLibraries() {
  vehGpu_.resize(vehLib_.count());
  for (int i = 0; i < vehLib_.count(); i++) {
    const VehicleAsset& a = vehLib_.getByArch(i);
    for (int l = 0; l < LOD_COUNT; l++) {
      uploadGpuMesh(a.body.lods[l], &vehGpu_[i].body[l]);
      uploadGpuMesh(a.wheel.lods[l], &vehGpu_[i].wheel[l]);
    }
  }
  for (int p = 0; p < PROP_COUNT; p++) {
    for (int l = 0; l < LOD_COUNT; l++) {
      uploadGpuMesh(envLib_.getProp(static_cast<PropKind>(p)).lods[l], &propGpu_[p][l]);
    }
  }
  for (int l = 0; l < LOD_COUNT; l++) {
    uploadGpuMesh(envLib_.getAirplane().lods[l], &airplaneGpu_[l]);
  }
}

void Renderer::drawGpuMesh(const GpuMesh& m, const M4& model, const M4& vp) {
  if (m.indexCount <= 0) return;
  glUniformMatrix4fv(uPbrMvp_, 1, GL_FALSE, vp.m);
  glUniformMatrix4fv(uPbrModel_, 1, GL_FALSE, model.m);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
  const GLsizei stride = sizeof(VertexPBR);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(12));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(24));
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(32));
  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(44));
  glDrawElements(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr);
}


void Renderer::renderShadowPass(const Game& game, const M4& lightVP) {
  if (!shadowFbo_ || !envPopulated_) return;
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
  glViewport(0, 0, 2048, 2048);
  glClear(GL_DEPTH_BUFFER_BIT);
  glUseProgram(shadowProg_);
  glEnableVertexAttribArray(0);

  auto drawDepth = [&](const GpuMesh& m, const M4& model) {
    if (m.indexCount <= 0) return;
    M4 mvp = matMul(lightVP, model);
    glUniformMatrix4fv(uShadMvp_, 1, GL_FALSE, mvp.m);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPBR), nullptr);
    glDrawElements(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr);
  };

  for (size_t i = 0; i < landmarkLib_.instances().size(); i++) {
    const auto& lm = landmarkLib_.instances()[i];
    float dx = lm.worldPos.x - game.px, dz = lm.worldPos.z - game.pz;
    if (dx * dx + dz * dz > 160.0f * 160.0f) continue;
    drawDepth(landmarkGpu_[i][LOD1], matMul(matTranslate(lm.worldPos), matRotY(lm.yaw)));
  }
  for (const auto& p : propInstances_) {
    float dx = p.pos.x - game.px, dz = p.pos.z - game.pz;
    if (dx * dx + dz * dz > 85.0f * 85.0f) continue;
    drawDepth(propGpu_[p.kind][LOD1],
              matMul(matTranslate(p.pos), matMul(matRotY(p.yaw), matScale(v3(p.scale, p.scale, p.scale)))));
  }
  auto drawVehDepth = [&](int arch, int packVariant, float x, float z, float heading) {
    float dx = x - game.px, dz = z - game.pz;
    if (dx * dx + dz * dz > 80.0f * 80.0f) return;
    float vy = game.map.roadSurfaceY(x, z);
    M4 m = matMul(matTranslate(v3(x, vy, z)), matRotY(heading));
    if (arch < ARCH_TUKTUK && !vehPackGpu_.empty() && packVariant >= 0) {
      size_t idx = static_cast<size_t>(packVariant) % vehPackGpu_.size();
      drawDepth(vehPackGpu_[idx][1], m);
      return;
    }
    int mIdx = (arch >= 0 && arch < vehLib_.count()) ? arch : 0;
    drawDepth(vehGpu_[mIdx].body[LOD1], m);
  };
  int playerArch = vehLib_.archForModel(game.model);
  if (game.onFoot) drawVehDepth(playerArch, game.playerVariant, game.carX, game.carZ, game.carHeading);
  else drawVehDepth(playerArch, game.playerVariant, game.px, game.pz, game.heading);
  for (const auto& c : game.traffic) {
    drawVehDepth(getVehicleVariant(c.variant).arch, c.variant, c.x, c.z, c.heading);
  }
  if (!charBatch_.empty() && charVbo_ && charIbo_) {
    M4 ident = matIdentity();
    glUniformMatrix4fv(uShadMvp_, 1, GL_FALSE, matMul(lightVP, ident).m);
    glBindBuffer(GL_ARRAY_BUFFER, charVbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, charIbo_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPBR), nullptr);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(charBatch_.indices.size()), GL_UNSIGNED_INT, nullptr);
  }

  glDisableVertexAttribArray(0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, width_, height_);
}

void Renderer::drawPbrScene(const Game& game, const HudState& hud, const M4& vp, const M4& lightVP, float night,
                            const V3& sunDir, const V3& dayColor, const V3& fogColor,
                            float timeSeconds) {
  if (!envPopulated_) {
    landmarkLib_.buildAll(game);
    landmarkGpu_.resize(landmarkLib_.instances().size());
    for (size_t i = 0; i < landmarkLib_.instances().size(); i++) {
      for (int l = 0; l < LOD_COUNT; l++) {
        uploadGpuMesh(landmarkLib_.instances()[i].lodGroup.lods[l], &landmarkGpu_[i][l]);
      }
    }
    MeshData powerLines, bridges;
    envLib_.populateFromMap(game.map, propInstances_, powerLines, bridges);
    uploadGpuMesh(powerLines, &powerLinesGpu_);
    uploadGpuMesh(bridges, &bridgesGpu_);
    envPopulated_ = true;
  }

  glUseProgram(pbrProg_);
  glUniformMatrix4fv(uPbrLightVP_, 1, GL_FALSE, lightVP.m);
  glUniform1f(uPbrUsePaint_, 0.0f);
  glUniform3f(uPbrPaint_, 1.0f, 1.0f, 1.0f);
  glUniform3f(uPbrCam_, game.camX, game.camY, game.camZ);
  glUniform3f(uPbrSun_, sunDir.x, sunDir.y, sunDir.z);
  glUniform3f(uPbrDay_, dayColor.x, dayColor.y, dayColor.z);
  glUniform3f(uPbrFogColor_, fogColor.x, fogColor.y, fogColor.z);
  glUniform1f(uPbrFog_, kFogDensity);
  glUniform1f(uPbrNight_, night);

  glUniform1f(uPbrAlbedoMode_, 0.0f);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, asphaltNormTex_ ? asphaltNormTex_ : pbrNormTex_);
  glUniform1i(uPbrNormTex_, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, pbrSurfTex_);
  glUniform1i(uPbrSurfTex_, 1);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, shadowDepthTex_);
  glUniform1i(uPbrShadowTex_, 2);

  const M4 ident = matIdentity();
  drawGpuMesh(bridgesGpu_, ident, vp);
  drawGpuMesh(powerLinesGpu_, ident, vp);

  // 1. Phnom Penh 3D Landmarks with automatic LOD0-LOD3
  for (size_t i = 0; i < landmarkLib_.instances().size(); i++) {
    const auto& lm = landmarkLib_.instances()[i];
    float dx = lm.worldPos.x - game.camX;
    float dz = lm.worldPos.z - game.camZ;
    float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > 2200.0f) continue;
    int lod = lm.lodGroup.selectLOD(dist);
    M4 model = matMul(matTranslate(lm.worldPos), matRotY(lm.yaw));
    if (monumentTex_) {
      glActiveTexture(GL_TEXTURE3);
      glBindTexture(GL_TEXTURE_2D, monumentTex_);
      glUniform1i(uPbrAlbedoTex_, 3);
      glUniform1f(uPbrAlbedoMode_, 1.0f);
    }
    drawGpuMesh(landmarkGpu_[i][lod], model, vp);
  }
  glUniform1f(uPbrAlbedoMode_, 0.0f);

  // 2. 3D Trees & Street Furniture with LOD0-LOD3 & distance culling
  for (const auto& p : propInstances_) {
    float dx = p.pos.x - game.camX;
    float dz = p.pos.z - game.camZ;
    float dist2 = dx * dx + dz * dz;
    if (dist2 > 280.0f * 280.0f) continue;
    float dist = std::sqrt(dist2);
    int lod = envLib_.getProp(p.kind).selectLOD(dist);
    M4 model = matMul(matTranslate(p.pos), matMul(matRotY(p.yaw), matScale(v3(p.scale, p.scale, p.scale))));
    if (p.kind == PROP_TREE && foliageTex_) {
      glActiveTexture(GL_TEXTURE3);
      glBindTexture(GL_TEXTURE_2D, foliageTex_);
      glUniform1i(uPbrAlbedoTex_, 3);
      glUniform1f(uPbrAlbedoMode_, 2.0f);
    } else {
      glUniform1f(uPbrAlbedoMode_, 0.0f);
    }
    drawGpuMesh(propGpu_[p.kind][lod], model, vp);
  }
  glUniform1f(uPbrAlbedoMode_, 0.0f);

  // 3. Player & Traffic 3D Vehicles (100 Car & Motorcycle Variants) + Animated Wheels
  auto drawVehicle = [&](int arch, int packVariant, float x, float z, float heading, float steerAng, float spinAng) {
    float dx = x - game.camX, dz = z - game.camZ;
    float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > 250.0f) return;
    const bool isOpenMotoOrTuk = (arch >= ARCH_TUKTUK);
    if (!isOpenMotoOrTuk && !vehPackGpu_.empty() && vehPackTex_ && packVariant >= 0) {
      size_t idx = static_cast<size_t>(packVariant) % vehPackGpu_.size();
      int lod = dist < 24.0f ? 0 : (dist < 75.0f ? 1 : 2);
      float vy = game.map.roadSurfaceY(x, z);
      M4 carMat = matMul(matTranslate(v3(x, vy, z)), matRotY(heading));
      glActiveTexture(GL_TEXTURE3);
      glBindTexture(GL_TEXTURE_2D, vehPackTex_);
      glUniform1i(uPbrAlbedoTex_, 3);
      glUniform1f(uPbrAlbedoMode_, 3.0f);
      drawGpuMesh(vehPackGpu_[idx][lod], carMat, vp);
      glUniform1f(uPbrAlbedoMode_, 0.0f);
      return;
    }
    int mIdx = (arch >= 0 && arch < vehLib_.count()) ? arch : 0;
    const VehicleAsset& va = vehLib_.getByArch(mIdx);
    int lod = va.body.selectLOD(dist);
    float vy = game.map.roadSurfaceY(x, z);
    M4 carMat = matMul(matTranslate(v3(x, vy, z)), matRotY(heading));
    drawGpuMesh(vehGpu_[mIdx].body[lod], carMat, vp);

    int wLod = std::min(lod, static_cast<int>(LOD2));
    for (const auto& wm : va.wheels) {
      M4 wMat = matMul(carMat, matTranslate(wm.offset));
      if (wm.steerable && std::fabs(steerAng) > 0.001f) {
        wMat = matMul(wMat, matRotY(steerAng));
      }
      wMat = matMul(wMat, matRotX(spinAng));
      drawGpuMesh(vehGpu_[mIdx].wheel[wLod], wMat, vp);
    }
  };

  float playerSpin = game.distanceDriven / 0.39f;
  glUniform1f(uPbrUsePaint_, vehPackGpu_.empty() ? 1.0f : 0.0f);
  glUniform3f(uPbrPaint_, 0.86f, 0.10f, 0.14f);  // Metallic crimson sports car paint
  int pArch = vehLib_.archForModel(game.model);
  if (game.onFoot) {
    drawVehicle(pArch, game.playerVariant, game.carX, game.carZ, game.carHeading, 0.0f, playerSpin);
  } else {
    drawVehicle(pArch, game.playerVariant, game.px, game.pz, game.heading, hud.steer * 0.45f, playerSpin);
  }
  for (size_t i = 0; i < game.traffic.size(); i++) {
    const auto& c = game.traffic[i];
    const VehicleVariant vv = getVehicleVariant(c.variant);
    glUniform1f(uPbrUsePaint_, vehPackGpu_.empty() ? 1.0f : 0.0f);
    glUniform3f(uPbrPaint_, vv.paintColor.x, vv.paintColor.y, vv.paintColor.z);
    float cSpin = (c.s * c.dir) / 0.35f;
    drawVehicle(vv.arch, c.variant, c.x, c.z, c.heading, 0.0f, cSpin);
  }
  glUniform1f(uPbrUsePaint_, 0.0f);

  // 3b. 3D Commercial Airplanes flying in the sky over Phnom Penh
  for (const Airplane& a : game.planes) {
    float dx = a.x - game.camX, dz = a.z - game.camZ;
    float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > 2200.0f) continue;
    int lod = envLib_.getAirplane().selectLOD(dist * 0.18f);
    M4 planeMat = matMul(matTranslate(v3(a.x, a.y, a.z)),
                         matMul(matRotY(a.heading), matRotZ(a.bank)));
    drawGpuMesh(airplaneGpu_[lod], planeMat, vp);
  }

  // 4. Rigged & Animated 3D Pedestrians (100 Variants) + Riders + Player
  charBatch_.clear();
  if (game.onFoot) {
    CharAnimState pState = ANIM_IDLE;
    if (game.swimming) pState = ANIM_SWIM;
    else if (game.py > 0.05f) pState = ANIM_JUMP;
    else if (std::fabs(game.speed) > 4.2f) pState = ANIM_RUN;
    else if (std::fabs(game.speed) > 0.25f) pState = ANIM_WALK;
    M4 pRoot = matMul(matTranslate(v3(game.px, game.py, game.pz)), matRotY(game.heading));
    charRig_.emitPosedMesh(charBatch_, LOD0, pState, game.walkPhase, pRoot, game.playerVariant);
  } else {
    float drvY = game.map.roadSurfaceY(game.px, game.pz);
    M4 drvRoot;
    if (game.model == VEH_TUKTUK || game.model == VEH_MOTO) {
      float fwdOff = (game.model == VEH_TUKTUK) ? 0.35f : -0.15f;
      drvRoot = matMul(matTranslate(v3(game.px + std::sin(game.heading) * fwdOff, drvY + 0.68f,
                                       game.pz + std::cos(game.heading) * fwdOff)),
                       matRotY(game.heading));
    } else if (vehPackGpu_.empty()) {
      drvRoot = matMul(matTranslate(v3(game.px - std::cos(game.heading) * 0.36f, drvY + 0.28f,
                                       game.pz + std::sin(game.heading) * 0.36f)),
                       matRotY(game.heading));
      charRig_.emitPosedMesh(charBatch_, LOD1, ANIM_DRIVE, timeSeconds, drvRoot, game.playerVariant);
    }
    if (game.model == VEH_TUKTUK || game.model == VEH_MOTO) {
      charRig_.emitPosedMesh(charBatch_, LOD1, ANIM_DRIVE, timeSeconds, drvRoot, game.playerVariant);
    }
  }
  // Traffic motorcycle & tuk-tuk 3D riders
  for (size_t i = 0; i < game.traffic.size(); i++) {
    const auto& c = game.traffic[i];
    if (c.model != VEH_MOTO && c.model != VEH_TUKTUK) continue;
    float dx = c.x - game.camX, dz = c.z - game.camZ;
    if (dx * dx + dz * dz > 110.0f * 110.0f) continue;
    float fwdOff = (c.model == VEH_TUKTUK) ? 0.35f : -0.15f;
    float rY = game.map.roadSurfaceY(c.x, c.z) + 0.68f;
    M4 rRoot = matMul(matTranslate(v3(c.x + std::sin(c.heading) * fwdOff, rY,
                                      c.z + std::cos(c.heading) * fwdOff)),
                      matRotY(c.heading));
    charRig_.emitPosedMesh(charBatch_, LOD2, ANIM_DRIVE, timeSeconds, rRoot, c.variant);
  }

  for (size_t i = 0; i < game.peds.size(); i++) {
    const auto& p = game.peds[i];
    float dx = p.x - game.camX, dz = p.z - game.camZ;
    float dist = std::sqrt(dx * dx + dz * dz);
    if (dist > 115.0f) continue;
    int lod = dist < 18.0f ? LOD0 : (dist < 55.0f ? LOD1 : LOD2);
    CharAnimState st = (p.running || p.speed > 2.4f) ? ANIM_RUN : ANIM_WALK;
    M4 pRoot = matMul(matTranslate(v3(p.x, 0.0f, p.z)), matRotY(p.heading));
    charRig_.emitPosedMesh(charBatch_, lod, st, p.phase, pRoot, p.variant);
  }
  if (!charBatch_.empty()) {
    if (charRig_.hasRealMesh() && ((charRig_.hasRealPack() && humanPackTex_) || humanTex_)) {
      glActiveTexture(GL_TEXTURE3);
      glBindTexture(GL_TEXTURE_2D, (charRig_.hasRealPack() && humanPackTex_) ? humanPackTex_ : humanTex_);
      glUniform1i(uPbrAlbedoTex_, 3);
      glUniform1f(uPbrAlbedoMode_, 3.0f);
    }
    glUniformMatrix4fv(uPbrMvp_, 1, GL_FALSE, vp.m);
    glUniformMatrix4fv(uPbrModel_, 1, GL_FALSE, ident.m);
    glBindBuffer(GL_ARRAY_BUFFER, charVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(charBatch_.vertices.size() * sizeof(VertexPBR)),
                 charBatch_.vertices.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, charIbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(charBatch_.indices.size() * sizeof(uint32_t)),
                 charBatch_.indices.data(), GL_DYNAMIC_DRAW);
    const GLsizei stride = sizeof(VertexPBR);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(24));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(32));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(44));
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(charBatch_.indices.size()),
                   GL_UNSIGNED_INT, nullptr);
    glUniform1f(uPbrAlbedoMode_, 0.0f);
  }
  glDisableVertexAttribArray(4);
  glDisableVertexAttribArray(3);
  glDisableVertexAttribArray(2);
  glDisableVertexAttribArray(1);
  glDisableVertexAttribArray(0);
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::buildShadowVertices(const Game& game) {
  shadowVerts_.clear();
  auto blob = [&](float cx, float cz, float heading, float halfLen, float halfWid) {
    const float s = std::sin(heading), c = std::cos(heading);
    // forward = (sin, cos), right = (cos, -sin)
    const float fx = s * halfLen, fz = c * halfLen;
    const float gx = c * halfWid, gz = -s * halfWid;
    const float y = game.map.roadSurfaceY(cx, cz) + 0.015f;
    const float ax = cx - fx - gx, az = cz - fz - gz;
    const float bx = cx - fx + gx, bz = cz - fz + gz;
    const float dx = cx + fx + gx, dz = cz + fz + gz;
    const float ex = cx + fx - gx, ez = cz + fz - gz;
    auto v = [&](float x, float z) {
      shadowVerts_.push_back(x);
      shadowVerts_.push_back(y);
      shadowVerts_.push_back(z);
      shadowVerts_.push_back(-1.0f);
      shadowVerts_.push_back(-0.55f);   // negative v encodes the alpha
      shadowVerts_.push_back(0.05f);
      shadowVerts_.push_back(0.05f);
      shadowVerts_.push_back(0.06f);
    };
    v(ax, az); v(bx, bz); v(dx, dz);
    v(ax, az); v(dx, dz); v(ex, ez);
  };

  const VehicleDims pd = vehicleDims(game.model);
  if (game.onFoot) {
    blob(game.px, game.pz, game.heading, 0.38f, 0.38f);
    blob(game.carX, game.carZ, game.carHeading, pd.length * 0.5f + 0.15f, pd.width * 0.5f + 0.15f);
  } else {
    blob(game.px, game.pz, game.heading, pd.length * 0.5f + 0.15f, pd.width * 0.5f + 0.15f);
  }
  for (const TrafficCar& t : game.traffic) {
    const VehicleDims d = vehicleDims(t.model);
    blob(t.x, t.z, t.heading, d.length * 0.5f + 0.15f, d.width * 0.5f + 0.15f);
  }
  for (const Pedestrian& p : game.peds) {
    const float dx = p.x - game.camX, dz = p.z - game.camZ;
    if (dx * dx + dz * dz > 190.0f * 190.0f) continue;
    blob(p.x, p.z, p.heading, 0.34f, 0.34f);
  }
}

namespace {

// Tiny 3x5 pixel font: five rows per glyph, bit 0 = left column.
static const unsigned char kFont3x5[][5] = {
  {2,5,7,5,5},
  {3,5,3,5,3},
  {6,1,1,1,6},
  {3,5,5,5,3},
  {7,1,3,1,7},
  {7,1,3,1,1},
  {6,1,5,5,6},
  {5,5,7,5,5},
  {7,2,2,2,7},
  {4,4,4,5,2},
  {5,5,3,5,5},
  {1,1,1,1,7},
  {5,7,7,5,5},
  {3,5,5,5,5},
  {2,5,5,5,2},
  {3,5,3,1,1},
  {2,5,5,3,6},
  {3,5,3,5,5},
  {6,1,2,4,3},
  {7,2,2,2,2},
  {5,5,5,5,7},
  {5,5,5,5,2},
  {5,5,7,7,5},
  {5,5,2,5,5},
  {5,5,2,2,2},
  {7,4,2,1,7},
  {4,4,2,1,1},
  {0,0,7,0,0},
  {0,0,0,0,2},
  {0,2,0,2,0},
  {0,0,0,0,0},
  {2,3,2,2,7},
  {3,4,2,1,7},
  {3,4,2,4,3},
  {5,5,7,4,4},
  {7,1,3,4,3},
  {6,1,7,5,7},
  {7,4,2,2,2},
  {7,5,7,5,7},
  {7,5,7,4,3},
  {7,5,5,5,7}
};
static const char kFontChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ/-.: 1234567890";

int glyphIndex(char c) {
  if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  for (int i = 0; kFontChars[i]; ++i) {
    if (kFontChars[i] == c) return i;
  }
  return -1;
}

}  // namespace

void Renderer::buildHud(const Game& game, const HudState& hud) {
  hudVerts_.clear();
  const float ax = aspect();

  // Direct NDC quad (x is already in NDC).
  auto quadN = [&](float x, float y, float w, float h, float r, float g, float b, float a) {
    const float x1 = x + w, y1 = y + h;
    const float px[6] = {x, x1, x1, x, x1, x};
    const float py[6] = {y, y, y1, y, y1, y1};
    for (int i = 0; i < 6; i++) {
      hudVerts_.push_back(px[i]);
      hudVerts_.push_back(py[i]);
      hudVerts_.push_back(r);
      hudVerts_.push_back(g);
      hudVerts_.push_back(b);
      hudVerts_.push_back(a);
    }
  };
  // Triangle in height units (x scaled by the aspect so shapes stay square).
  auto tri = [&](float x0, float y0, float x1, float y1, float x2, float y2, float r,
                 float g, float b, float a) {
    const float px[3] = {x0 / ax, x1 / ax, x2 / ax};
    const float py[3] = {y0, y1, y2};
    for (int i = 0; i < 3; i++) {
      hudVerts_.push_back(px[i]);
      hudVerts_.push_back(py[i]);
      hudVerts_.push_back(r);
      hudVerts_.push_back(g);
      hudVerts_.push_back(b);
      hudVerts_.push_back(a);
    }
  };
  auto quad = [&](float x, float y, float w, float h, float r, float g, float b, float a) {
    quadN(x / ax, y, w / ax, h, r, g, b, a);
  };
  auto disc = [&](float cx, float cy, float rad, float r, float g, float b, float a,
                  int seg = 20) {
    for (int i = 0; i < seg; i++) {
      const float t0 = 6.2831853f * i / seg, t1 = 6.2831853f * (i + 1) / seg;
      tri(cx, cy, cx + std::cos(t0) * rad, cy + std::sin(t0) * rad,
          cx + std::cos(t1) * rad, cy + std::sin(t1) * rad, r, g, b, a);
    }
  };
  // Annulus sector between angles a0..a1 (radians, counter-clockwise).
  auto arc = [&](float cx, float cy, float r0, float r1, float a0, float a1, float r,
                 float g, float b, float a) {
    const int seg = 40;
    for (int i = 0; i < seg; i++) {
      const float t0 = a0 + (a1 - a0) * i / seg, t1 = a0 + (a1 - a0) * (i + 1) / seg;
      const float c0 = std::cos(t0), s0 = std::sin(t0);
      const float c1 = std::cos(t1), s1 = std::sin(t1);
      const float xi0 = cx + c0 * r0, yi0 = cy + s0 * r0;
      const float xo0 = cx + c0 * r1, yo0 = cy + s0 * r1;
      const float xi1 = cx + c1 * r0, yi1 = cy + s1 * r0;
      const float xo1 = cx + c1 * r1, yo1 = cy + s1 * r1;
      tri(xi0, yi0, xo0, yo0, xo1, yo1, r, g, b, a);
      tri(xi0, yi0, xo1, yo1, xi1, yi1, r, g, b, a);
    }
  };
  auto star = [&](float cx, float cy, float rad, float r, float g, float b, float a) {
    float px[10], py[10];
    for (int i = 0; i < 10; i++) {
      const float ang = 1.5707963f + 6.2831853f * i / 10.0f;
      const float rr = (i & 1) ? rad * 0.44f : rad;
      px[i] = cx + std::cos(ang) * rr;
      py[i] = cy + std::sin(ang) * rr;
    }
    for (int i = 0; i < 10; i++) {
      const int j = (i + 1) % 10;
      tri(cx, cy, px[i], py[i], px[j], py[j], r, g, b, a);
    }
  };
  auto text = [&](const char* s, float x, float y, float px, float r, float g, float b,
                  float a) {
    for (const char* p = s; *p; ++p) {
      const int gi = glyphIndex(*p);
      if (gi < 0) {
        x += px * 4.0f;
        continue;
      }
      for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
          if (kFont3x5[gi][row] & (1u << col)) {
            quad(x + col * px, y + (4 - row) * px, px * 0.86f, px * 0.86f, r, g, b, a);
          }
        }
      }
      x += px * 4.0f;
    }
  };
  auto textWidth = [&](const char* s, float px) {
    int n = 0;
    for (const char* p = s; *p; ++p) n++;
    return n * px * 4.0f;
  };

  static const unsigned char kSeg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66,
                                         0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  auto seg = [&](int digit, float x, float y, float w, float h, float cr, float cg,
                 float cb, float ca) {
    const unsigned char sg = kSeg[digit % 10];
    const float t = w * 0.20f;
    if (sg & 0x01) quad(x + t, y + h - t, w - 2 * t, t, cr, cg, cb, ca);
    if (sg & 0x02) quad(x + w - t, y + h * 0.5f, t, h * 0.5f - t, cr, cg, cb, ca);
    if (sg & 0x04) quad(x + w - t, y, t, h * 0.5f - t, cr, cg, cb, ca);
    if (sg & 0x08) quad(x + t, y, w - 2 * t, t, cr, cg, cb, ca);
    if (sg & 0x10) quad(x, y, t, h * 0.5f - t, cr, cg, cb, ca);
    if (sg & 0x20) quad(x, y + h * 0.5f, t, h * 0.5f - t, cr, cg, cb, ca);
    if (sg & 0x40) quad(x + t, y + h * 0.5f - t * 0.5f, w - 2 * t, t, cr, cg, cb, ca);
  };
  auto panel = [&](float x, float y, float w, float h, float cr, float cg, float cb,
                   float ca) {
    quad(x, y, w, h, cr, cg, cb, ca);
    disc(x + h * 0.5f, y + h * 0.5f, h * 0.5f, cr, cg, cb, ca, 10);
    disc(x + w - h * 0.5f, y + h * 0.5f, h * 0.5f, cr, cg, cb, ca, 10);
  };

  if (hud.fullMap) {
    const float rZ = hud.fullMapRange;
    auto worldToHud = [&](float wx, float wz, float* ox, float* oy) {
      *ox = (wx - hud.fullMapCenterX) / rZ;
      *oy = -(wz - hud.fullMapCenterZ) / rZ;
    };

    // Phnom Penh Google-Maps style landmark pins & district/river labels
    struct MapPoi { double lat, lon; const char* name; float r, g, b; };
    static const MapPoi kMapPois[] = {
        {11.5564, 104.9282, "INDEPENDENCE MONUMENT", 0.98f, 0.58f, 0.12f},
        {11.5637, 104.9313, "ROYAL PALACE",          0.98f, 0.82f, 0.24f},
        {11.5761, 104.9231, "WAT PHNOM",             0.96f, 0.72f, 0.28f},
        {11.5696, 104.9212, "CENTRAL MARKET",        0.95f, 0.52f, 0.30f},
        {11.5586, 104.9122, "OLYMPIC STADIUM",       0.32f, 0.88f, 0.52f},
        {11.5734, 104.9189, "VATTANAC CAPITAL",      0.32f, 0.82f, 0.98f},
        {11.5658, 104.9291, "NATIONAL MUSEUM",       0.92f, 0.44f, 0.28f},
        {11.5553, 104.9377, "NAGAWORLD",             0.96f, 0.78f, 0.26f},
        {11.5475, 104.9328, "AEON MALL 1",           0.92f, 0.36f, 0.70f},
        {11.5535, 104.9435, "KOH PICH",              0.30f, 0.92f, 0.80f},
        {11.5880, 104.8975, "MOUNTAIN ZONE (HIGHLANDS)", 0.46f, 0.90f, 0.42f},
    };
    for (const auto& poi : kMapPois) {
      float wx, wz, mx, my;
      game.worldFromLatLon(poi.lat, poi.lon, &wx, &wz);
      worldToHud(wx, wz, &mx, &my);
      if (std::fabs(mx) < ax - 0.08f && std::fabs(my) < 0.88f) {
        disc(mx, my, 0.024f, poi.r, poi.g, poi.b, 0.98f, 14);
        disc(mx, my, 0.010f, 1.0f, 1.0f, 1.0f, 0.98f, 10);
        float lw = textWidth(poi.name, 0.0046f);
        panel(mx - lw * 0.5f - 0.016f, my + 0.032f, lw + 0.032f, 0.038f,
              0.04f, 0.05f, 0.08f, 0.86f);
        text(poi.name, mx - lw * 0.5f, my + 0.043f, 0.0046f,
             poi.r, poi.g, poi.b, 0.98f);
      }
    }
    struct MapZoneLbl { float wx, wz; const char* name; bool water; };
    static const MapZoneLbl kMapZones[] = {
        {-200.0f, -1350.0f, "DAUN PENH", false},
        { 150.0f,   750.0f, "BKK 1", false},
        {-1900.0f, -850.0f, "TOUL KORK", false},
        {-200.0f,  1750.0f, "TOUL TOM POUNG", false},
        {1150.0f, -1200.0f, "TONLE SAP RIVER", true},
        {1850.0f,   200.0f, "MEKONG RIVER", true},
    };
    for (const auto& z : kMapZones) {
      float mx, my;
      worldToHud(z.wx, z.wz, &mx, &my);
      if (std::fabs(mx) < ax - 0.10f && std::fabs(my) < 0.88f) {
        float lw = textWidth(z.name, 0.0052f);
        text(z.name, mx - lw * 0.5f, my, 0.0052f,
             z.water ? 0.52f : 0.82f, z.water ? 0.84f : 0.86f, z.water ? 1.0f : 0.92f, 0.72f);
      }
    }
    // Parked car marker when on foot
    if (game.onFoot) {
      float cx, cy;
      worldToHud(game.carX, game.carZ, &cx, &cy);
      if (std::fabs(cx) < ax && std::fabs(cy) < 1.0f) {
        disc(cx, cy, 0.024f, 0.25f, 0.85f, 0.98f, 0.98f, 14);
      }
    }
    // Player directional arrow
    {
      float pxh, pyh;
      worldToHud(game.px, game.pz, &pxh, &pyh);
      if (std::fabs(pxh) < ax && std::fabs(pyh) < 1.0f) {
        const float mh = 0.046f;
        const float s = std::sin(game.heading), c = std::cos(game.heading);
        auto rotPt = [&](float lx, float ly, float* ox, float* oy) {
          *ox = pxh - lx * c + ly * s;
          *oy = pyh - lx * s - ly * c;
        };
        float x0, y0, x1, y1, x2, y2;
        rotPt(0.0f, mh, &x0, &y0);
        rotPt(-mh * 0.62f, -mh * 0.72f, &x1, &y1);
        rotPt(mh * 0.62f, -mh * 0.72f, &x2, &y2);
        tri(x0, y0, x1, y1, x2, y2, 1.0f, 0.92f, 0.18f, 1.0f);
      }
    }

    // Top-left title bar
    {
      const char* ttl = "PHNOM PENH MAP";
      float tw = textWidth(ttl, 0.0085f);
      panel(-ax + 0.05f, 0.80f, tw + 0.10f, 0.11f, 0.04f, 0.06f, 0.10f, 0.90f);
      text(ttl, -ax + 0.10f, 0.835f, 0.0085f, 0.45f, 0.88f, 0.98f, 1.0f);
    }
    // Top-right CLOSE button
    {
      const float bw = 0.23f, bh = 0.11f, bx = ax - 0.05f - bw, by = 0.80f;
      panel(bx, by, bw, bh, 0.78f, 0.16f, 0.18f, 0.94f);
      float cw = textWidth("CLOSE", 0.0080f);
      text("CLOSE", bx + (bw - cw) * 0.5f, by + 0.035f, 0.0080f, 1, 1, 1, 1);
    }
    // Bottom-right + / - zoom buttons
    {
      const float zx = ax - 0.14f, zPlusY = -0.48f, zMinusY = -0.74f, zr = 0.095f;
      disc(zx, zPlusY, zr, 0.06f, 0.08f, 0.12f, 0.92f, 20);
      arc(zx, zPlusY, zr * 0.88f, zr, 0.0f, 6.2831853f, 0.45f, 0.88f, 0.98f, 0.90f);
      quad(zx - 0.045f, zPlusY - 0.010f, 0.090f, 0.020f, 1, 1, 1, 0.98f);
      quad(zx - 0.010f, zPlusY - 0.045f, 0.020f, 0.090f, 1, 1, 1, 0.98f);

      disc(zx, zMinusY, zr, 0.06f, 0.08f, 0.12f, 0.92f, 20);
      arc(zx, zMinusY, zr * 0.88f, zr, 0.0f, 6.2831853f, 0.45f, 0.88f, 0.98f, 0.90f);
      quad(zx - 0.045f, zMinusY - 0.010f, 0.090f, 0.020f, 1, 1, 1, 0.98f);
    }
    // Bottom-left CENTER button
    {
      const float bw = 0.30f, bh = 0.11f, bx = -ax + 0.06f, by = -0.80f;
      panel(bx, by, bw, bh, 0.06f, 0.08f, 0.12f, 0.92f);
      float cw = textWidth("CENTER", 0.0075f);
      text("CENTER", bx + (bw - cw) * 0.5f, by + 0.036f, 0.0075f, 0.96f, 0.97f, 0.99f, 1);
    }
    return;
  }

  // ---------------- left controls: walking joystick vs driving steering buttons ----------------
  if (game.onFoot) {
    const float px0 = -ax + 0.34f, py0 = -0.58f, pr = 0.215f;
    disc(px0, py0, pr * 1.04f, 0.04f, 0.05f, 0.06f, 0.45f, 28);
    disc(px0, py0, pr, 0.10f, 0.12f, 0.14f, 0.38f, 28);
    arc(px0, py0, pr * 0.90f, pr, 0.0f, 6.2831853f, 0.85f, 0.88f, 0.92f, 0.65f);
    const float knobX = px0 + hud.steer * pr * 0.44f;
    const float knobY = py0 + clampf(game.speed / 6.8f, -1.0f, 1.0f) * pr * 0.38f;
    disc(knobX, knobY, pr * 0.42f, 0.88f, 0.90f, 0.94f, 0.62f, 20);
    // 4-way directional chevrons for walking
    tri(px0 - pr * 0.76f, py0, px0 - pr * 0.48f, py0 + pr * 0.18f, px0 - pr * 0.48f,
        py0 - pr * 0.18f, 0.96f, 0.97f, 1.0f, 0.88f);
    tri(px0 + pr * 0.76f, py0, px0 + pr * 0.48f, py0 + pr * 0.18f, px0 + pr * 0.48f,
        py0 - pr * 0.18f, 0.96f, 0.97f, 1.0f, 0.88f);
    tri(px0, py0 + pr * 0.76f, px0 - pr * 0.18f, py0 + pr * 0.48f, px0 + pr * 0.18f,
        py0 + pr * 0.48f, 0.96f, 0.97f, 1.0f, 0.88f);
    tri(px0, py0 - pr * 0.76f, px0 - pr * 0.18f, py0 - pr * 0.48f, px0 + pr * 0.18f,
        py0 - pr * 0.48f, 0.96f, 0.97f, 1.0f, 0.88f);
  } else {
    // Driving mode: dedicated Left / Right steering buttons
    const float lx = -ax + 0.23f, rx = -ax + 0.58f, sy = -0.60f, sr = 0.155f;
    const bool leftHeld = hud.steer < -0.15f;
    const bool rightHeld = hud.steer > 0.15f;
    disc(lx, sy, sr * 1.05f, 0.03f, 0.04f, 0.05f, 0.50f, 24);
    disc(lx, sy, sr, leftHeld ? 0.28f : 0.12f, leftHeld ? 0.62f : 0.14f,
         leftHeld ? 0.95f : 0.18f, 0.78f, 24);
    arc(lx, sy, sr * 0.88f, sr, 0.0f, 6.2831853f, 0.88f, 0.92f, 0.98f, 0.78f);
    tri(lx - sr * 0.40f, sy, lx + sr * 0.22f, sy + sr * 0.34f, lx + sr * 0.22f,
        sy - sr * 0.34f, 1, 1, 1, 0.96f);

    disc(rx, sy, sr * 1.05f, 0.03f, 0.04f, 0.05f, 0.50f, 24);
    disc(rx, sy, sr, rightHeld ? 0.28f : 0.12f, rightHeld ? 0.62f : 0.14f,
         rightHeld ? 0.95f : 0.18f, 0.78f, 24);
    arc(rx, sy, sr * 0.88f, sr, 0.0f, 6.2831853f, 0.88f, 0.92f, 0.98f, 0.78f);
    tri(rx + sr * 0.40f, sy, rx - sr * 0.22f, sy + sr * 0.34f, rx - sr * 0.22f,
        sy - sr * 0.34f, 1, 1, 1, 0.96f);
    text("STEER", (lx + rx) * 0.5f - textWidth("STEER", 0.0052f) * 0.5f,
         sy - sr - 0.046f, 0.0052f, 1, 1, 1, 0.92f);
  }

  // ---------------- speedometer (bottom-right beside BRAKE/GAS, matching GTA layout) ----------------
  if (!game.onFoot) {
    const float kmh = std::fabs(game.speedKmh());
    const float frac = clampf(kmh / 160.0f, 0.0f, 1.0f);
    const float sx = ax - 0.96f, sy = -0.68f, sr = 0.165f;
    disc(sx, sy, sr * 1.10f, 0.03f, 0.04f, 0.05f, 0.65f, 24);
    disc(sx, sy, sr * 0.99f, 0.09f, 0.10f, 0.12f, 0.80f, 24);
    const float a0 = 3.665f, a1 = -0.524f;
    arc(sx, sy, sr * 0.74f, sr * 0.94f, a0, a1, 0.16f, 0.17f, 0.19f, 0.95f);
    const float ar0 = a0 + (a1 - a0) * 0.82f;
    arc(sx, sy, sr * 0.74f, sr * 0.94f, ar0, a1, 0.86f, 0.16f, 0.14f, 0.95f);
    const float af = a0 + (a1 - a0) * frac;
    const float cR = frac < 0.55f ? 0.30f : (frac < 0.8f ? 0.98f : 0.95f);
    const float cG = frac < 0.55f ? 0.90f : (frac < 0.8f ? 0.78f : 0.24f);
    arc(sx, sy, sr * 0.74f, sr * 0.94f, a0, af, cR, cG, 0.32f, 1.0f);
    {
      const float cn = std::cos(af), sn = std::sin(af);
      tri(sx + cn * sr * 0.64f, sy + sn * sr * 0.64f,
          sx + cn * sr * 0.28f - sn * 0.009f, sy + sn * sr * 0.28f + cn * 0.009f,
          sx + cn * sr * 0.28f + sn * 0.009f, sy + sn * sr * 0.28f - cn * 0.009f,
          1.0f, 0.22f, 0.16f, 0.98f);
      disc(sx, sy, sr * 0.12f, 0.90f, 0.90f, 0.94f, 0.95f, 14);
    }
    int value = static_cast<int>(kmh + 0.5f);
    if (value > 999) value = 999;
    {
      const float dw = 0.025f, dh = 0.042f, gap = 0.007f;
      const int digits = value >= 100 ? 3 : (value >= 10 ? 2 : 1);
      const float total = digits * dw + (digits - 1) * gap;
      int v = value;
      for (int i = 0; i < digits; i++) {
        seg(v % 10, sx - total * 0.5f + (digits - 1 - i) * (dw + gap), sy + 0.026f,
            dw, dh, 1, 1, 1, 0.98f);
        v /= 10;
      }
      text("KM/H", sx - textWidth("KM/H", 0.0062f) * 0.5f, sy - 0.056f, 0.0062f,
           0.80f, 0.84f, 0.88f, 0.95f);
    }
    {
      const float fw = 0.26f, fx = sx - fw * 0.5f, fy = sy - 0.120f;
      quad(fx - 0.008f, fy - 0.008f, fw + 0.016f, 0.034f, 0.03f, 0.04f, 0.05f, 0.65f);
      const float fuel = clampf(game.fuel, 0.0f, 1.0f);
      quad(fx, fy, fw, 0.018f, 0.10f, 0.11f, 0.12f, 0.85f);
      quad(fx, fy, fw * fuel, 0.018f, fuel < 0.22f ? 0.95f : 0.28f,
           fuel < 0.22f ? 0.25f : 0.88f, 0.30f, 0.95f);
    }
  }

  // ---------------- action buttons (bottom-right: walking vs driving) ----------------
  if (game.onFoot) {
    // Walking mode: SPRINT, JUMP, and CAR (only shown when near a vehicle)
    const float gx = ax - 0.25f, gy = -0.60f, gr = 0.165f;
    disc(gx, gy, gr * 1.06f, 0.02f, 0.04f, 0.03f, 0.50f, 24);
    disc(gx, gy, gr, hud.gasHeld ? 0.34f : 0.16f, hud.gasHeld ? 0.95f : 0.66f,
         hud.gasHeld ? 0.38f : 0.26f, 0.80f, 24);
    arc(gx, gy, gr * 0.89f, gr, 0.0f, 6.2831853f, 0.90f, 0.98f, 0.92f, 0.78f);
    tri(gx, gy + gr * 0.42f, gx - gr * 0.32f, gy - gr * 0.16f, gx + gr * 0.32f,
        gy - gr * 0.16f, 1, 1, 1, 0.96f);
    text("SPRINT", gx - textWidth("SPRINT", 0.0056f) * 0.5f, gy - gr - 0.046f, 0.0056f, 1, 1, 1, 0.98f);

    const float bx = ax - 0.60f, by = -0.68f, br = 0.135f;
    disc(bx, by, br * 1.06f, 0.04f, 0.02f, 0.02f, 0.50f, 22);
    disc(bx, by, br, hud.brakeHeld ? 0.94f : 0.68f, hud.brakeHeld ? 0.26f : 0.18f,
         hud.brakeHeld ? 0.22f : 0.16f, 0.80f, 22);
    arc(bx, by, br * 0.88f, br, 0.0f, 6.2831853f, 0.96f, 0.90f, 0.90f, 0.75f);
    tri(bx, by + br * 0.38f, bx - br * 0.30f, by - br * 0.12f, bx + br * 0.30f,
        by - br * 0.12f, 1, 1, 1, 0.96f);
    text("JUMP", bx - textWidth("JUMP", 0.0056f) * 0.5f, by - br - 0.046f, 0.0056f, 1, 1, 1, 0.98f);

    if (game.nearVehicle(6.0f)) {
      const float cx2 = ax - 0.42f, cy2 = -0.30f, cr2 = 0.125f;
      disc(cx2, cy2, cr2 * 1.06f, 0.03f, 0.04f, 0.05f, 0.50f, 22);
      disc(cx2, cy2, cr2, 0.12f, 0.14f, 0.18f, 0.78f, 22);
      arc(cx2, cy2, cr2 * 0.88f, cr2, 0.0f, 6.2831853f, 0.92f, 0.94f, 0.98f, 0.78f);
      quad(cx2 - cr2 * 0.50f, cy2 - cr2 * 0.22f, cr2 * 1.00f, cr2 * 0.28f, 1, 1, 1, 0.96f);
      quad(cx2 - cr2 * 0.34f, cy2 + cr2 * 0.06f, cr2 * 0.68f, cr2 * 0.22f, 1, 1, 1, 0.96f);
      disc(cx2 - cr2 * 0.28f, cy2 - cr2 * 0.24f, cr2 * 0.12f, 0.15f, 0.15f, 0.18f, 1.0f, 10);
      disc(cx2 + cr2 * 0.28f, cy2 - cr2 * 0.24f, cr2 * 0.12f, 0.15f, 0.15f, 0.18f, 1.0f, 10);
      text("CAR", cx2 - textWidth("CAR", 0.0052f) * 0.5f, cy2 - cr2 - 0.042f, 0.0052f, 1, 1, 1, 0.96f);
    }
  } else {
    // Driving mode: GAS pedal, BRAKE pedal, and EXIT button
    const float gx = ax - 0.23f, gy = -0.58f, gr = 0.175f;
    disc(gx, gy, gr * 1.06f, 0.02f, 0.04f, 0.03f, 0.50f, 24);
    disc(gx, gy, gr, hud.gasHeld ? 0.34f : 0.16f, hud.gasHeld ? 0.95f : 0.66f,
         hud.gasHeld ? 0.38f : 0.26f, 0.84f, 24);
    arc(gx, gy, gr * 0.89f, gr, 0.0f, 6.2831853f, 0.90f, 0.98f, 0.92f, 0.82f);
    // Pedal icon
    quad(gx - gr * 0.24f, gy - gr * 0.42f, gr * 0.48f, gr * 0.84f, 1, 1, 1, 0.94f);
    quad(gx - gr * 0.18f, gy + gr * 0.04f, gr * 0.36f, gr * 0.07f, 0.18f, 0.60f, 0.24f, 0.95f);
    quad(gx - gr * 0.18f, gy - gr * 0.16f, gr * 0.36f, gr * 0.07f, 0.18f, 0.60f, 0.24f, 0.95f);
    text("GAS", gx - textWidth("GAS", 0.0058f) * 0.5f, gy - gr - 0.046f, 0.0058f, 1, 1, 1, 0.98f);

    const float bx = ax - 0.59f, by = -0.64f, br = 0.145f;
    disc(bx, by, br * 1.06f, 0.04f, 0.02f, 0.02f, 0.50f, 22);
    disc(bx, by, br, hud.brakeHeld ? 0.94f : 0.68f, hud.brakeHeld ? 0.26f : 0.18f,
         hud.brakeHeld ? 0.22f : 0.16f, 0.84f, 22);
    arc(bx, by, br * 0.88f, br, 0.0f, 6.2831853f, 0.96f, 0.90f, 0.90f, 0.78f);
    quad(bx - br * 0.36f, by - br * 0.26f, br * 0.72f, br * 0.52f, 1, 1, 1, 0.94f);
    quad(bx - br * 0.28f, by - br * 0.04f, br * 0.56f, br * 0.08f, 0.68f, 0.18f, 0.16f, 0.95f);
    text("BRAKE", bx - textWidth("BRAKE", 0.0056f) * 0.5f, by - br - 0.046f, 0.0056f, 1, 1, 1, 0.98f);

    const float cx2 = ax - 0.40f, cy2 = -0.26f, cr2 = 0.120f;
    disc(cx2, cy2, cr2 * 1.06f, 0.03f, 0.04f, 0.05f, 0.50f, 22);
    disc(cx2, cy2, cr2, 0.14f, 0.16f, 0.22f, 0.80f, 22);
    arc(cx2, cy2, cr2 * 0.88f, cr2, 0.0f, 6.2831853f, 0.95f, 0.82f, 0.30f, 0.85f);
    quad(cx2 - cr2 * 0.48f, cy2 - cr2 * 0.20f, cr2 * 0.96f, cr2 * 0.26f, 1, 1, 1, 0.96f);
    quad(cx2 - cr2 * 0.32f, cy2 + cr2 * 0.06f, cr2 * 0.64f, cr2 * 0.20f, 1, 1, 1, 0.96f);
    disc(cx2 - cr2 * 0.26f, cy2 - cr2 * 0.22f, cr2 * 0.11f, 0.15f, 0.15f, 0.18f, 1.0f, 10);
    disc(cx2 + cr2 * 0.26f, cy2 - cr2 * 0.22f, cr2 * 0.11f, 0.15f, 0.15f, 0.18f, 1.0f, 10);
    text("EXIT", cx2 - textWidth("EXIT", 0.0052f) * 0.5f, cy2 - cr2 - 0.042f, 0.0052f, 1, 1, 1, 0.96f);
  }

  // ---------------- circular GTA minimap frame + markers (NO black square!) ----------------
  const int mmPixels = static_cast<int>(std::min(width_, height_) * 0.28f);
  const int mmLeft = static_cast<int>(0.035f * width_);
  const int mmBottom = height_ - mmPixels - static_cast<int>(0.045f * height_);
  const float mmX = (2.0f * mmLeft) / width_ - 1.0f;
  const float mmY = (2.0f * mmBottom) / height_ - 1.0f;
  const float mmH = (2.0f * mmPixels) / height_;
  const float mmW = (2.0f * mmPixels) / width_;
  const float mmCxA = (mmX + mmW * 0.5f) * ax;
  const float mmCy = mmY + mmH * 0.5f;
  const float mmRad = mmH * 0.5f;

  arc(mmCxA, mmCy, mmRad * 1.04f, mmRad * 1.09f, 0.0f, 6.2831853f, 0.03f, 0.04f, 0.06f, 0.88f);
  arc(mmCxA, mmCy, mmRad * 0.95f, mmRad * 1.04f, 0.0f, 6.2831853f, 0.45f, 0.88f, 0.98f, 0.96f);

  {
    const float ny = mmCy + mmRad;
    disc(mmCxA, ny, 0.036f, 0.05f, 0.06f, 0.08f, 0.92f, 16);
    arc(mmCxA, ny, 0.031f, 0.037f, 0.0f, 6.2831853f, 0.92f, 0.94f, 0.96f, 0.92f);
    text("N", mmCxA - textWidth("N", 0.0072f) * 0.5f, ny - 0.017f, 0.0072f, 1, 1, 1, 0.98f);
  }
  {
    const float lw = mmRad * 1.65f;
    panel(mmCxA - lw * 0.5f, mmCy - mmRad - 0.068f, lw, 0.046f, 0.03f, 0.04f, 0.05f, 0.84f);
    const float tw = textWidth("PHNOM PENH", 0.0064f);
    text("PHNOM PENH", mmCxA - tw * 0.5f, mmCy - mmRad - 0.055f, 0.0064f,
         0.96f, 0.97f, 0.98f, 0.98f);
  }
  {
    float wx = (0.0f - game.px) / hud.minimapRange * mmRad;
    float wz = (0.0f - game.pz) / hud.minimapRange * mmRad;
    float wLen = std::hypot(wx, wz);
    if (wLen > mmRad * 0.86f) {
      wx *= (mmRad * 0.86f) / wLen;
      wz *= (mmRad * 0.86f) / wLen;
    }
    disc(mmCxA + wx, mmCy - wz, 0.020f, 0.98f, 0.58f, 0.12f, 0.98f, 12);
  }
  if (game.onFoot) {
    float dx = (game.carX - game.px) / hud.minimapRange * mmRad;
    float dz = (game.carZ - game.pz) / hud.minimapRange * mmRad;
    if (dx * dx + dz * dz < (mmRad * 0.88f) * (mmRad * 0.88f)) {
      disc(mmCxA + dx, mmCy - dz, 0.018f, 0.25f, 0.85f, 0.98f, 0.98f, 12);
    }
  }
  {
    float dMon = std::hypot(game.px, game.pz);
    const char* msg = dMon > 30.0f ? "GO TO INDEPENDENCE MONUMENT" : "INDEPENDENCE MONUMENT";
    float mw = textWidth(msg, 0.0062f);
    panel(-mw * 0.5f - 0.04f, 0.88f, mw + 0.08f, 0.056f, 0.04f, 0.05f, 0.07f, 0.65f);
    text(msg, -mw * 0.5f, 0.896f, 0.0062f, 0.98f, 0.98f, 1.0f, 0.96f);
  }
  {
    const float mh = 0.028f;
    const float s = std::sin(game.heading), c = std::cos(game.heading);
    auto rotPt = [&](float lx, float ly, float* ox, float* oy) {
      *ox = mmCxA - lx * c + ly * s;
      *oy = mmCy - lx * s - ly * c;
    };
    float x0, y0, x1, y1, x2, y2;
    rotPt(0.0f, mh, &x0, &y0);
    rotPt(-mh * 0.62f, -mh * 0.72f, &x1, &y1);
    rotPt(mh * 0.62f, -mh * 0.72f, &x2, &y2);
    tri(x0, y0, x1, y1, x2, y2, 1.0f, 0.92f, 0.18f, 1.0f);
  }

  // ---------------- top right: clock, money, wanted stars ----------------
  {
    // Clock plate with a sun/moon icon.
    const float pw = 0.265f, ph = 0.086f, pxc = ax - 0.05f - pw, pyc = 0.902f;
    panel(pxc, pyc, pw, ph, 0.02f, 0.03f, 0.04f, 0.80f);
    const bool isDay = game.timeOfDay > 6.0f && game.timeOfDay < 18.5f;
    disc(pxc + 0.045f, pyc + ph * 0.5f, 0.021f, isDay ? 1.0f : 0.92f,
         isDay ? 0.84f : 0.92f, isDay ? 0.20f : 0.80f, 0.95f, 16);
    if (!isDay) {
      disc(pxc + 0.053f, pyc + ph * 0.5f + 0.006f, 0.017f, 0.02f, 0.03f, 0.04f, 0.92f,
           14);
    }
    const int minutes = static_cast<int>(game.timeOfDay * 60.0f) % 1440;
    const int hh = (minutes / 60) % 24, mm = minutes % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
    text(buf, pxc + 0.082f, pyc + 0.032f, 0.0090f, 1.0f, 1.0f, 1.0f, 0.98f);
  }
  {
    // Money (GTA green).
    const int money = 24870 + static_cast<int>(game.distanceDriven * 3.0f);
    char buf[24];
    std::snprintf(buf, sizeof(buf), "$%07d", money % 10000000);
    const float pxm = 0.0135f;
    const float wm = textWidth(buf, pxm);
    text(buf, ax - 0.075f - wm, 0.772f, pxm, 0.42f, 0.96f, 0.36f, 1.0f);

    // Health (red) & Armor (white) bars below money
    const float bw2 = 0.265f, bx2 = ax - 0.05f - bw2;
    quad(bx2 - 0.004f, 0.716f, bw2 + 0.008f, 0.028f, 0.02f, 0.02f, 0.03f, 0.85f);
    quad(bx2, 0.720f, bw2 * clampf(game.health, 0.0f, 1.0f), 0.020f, 0.90f, 0.14f, 0.14f, 0.98f);
    quad(bx2 - 0.004f, 0.678f, bw2 + 0.008f, 0.028f, 0.02f, 0.02f, 0.03f, 0.85f);
    quad(bx2, 0.682f, bw2 * clampf(game.armor, 0.0f, 1.0f), 0.020f, 0.92f, 0.94f, 0.96f, 0.98f);
  }
  {
    // Wanted stars: three lit, two dark (GTA style).
    const float sxp = ax - 0.075f - 4 * 0.062f, syp = 0.735f, srad = 0.028f;
    for (int i = 0; i < 5; i++) {
      const bool lit = i < 3;
      star(sxp + i * 0.062f, syp, srad, lit ? 1.0f : 0.16f, lit ? 0.84f : 0.17f,
           lit ? 0.16f : 0.19f, 0.96f);
    }
  }
}

void Renderer::draw(const Game& game, const HudState& hud, float timeSeconds) {
  if (width_ <= 0 || height_ <= 0) return;
  frame_++;

  if (!roadVbo_ && !buildStaticGeometry(game)) return;

  glViewport(0, 0, width_, height_);

  // Sun and sky state from the clock (0..24 h).
  const float tod = game.timeOfDay;
  const float sunAngle = (tod - 6.0f) / 12.0f * 3.14159265f;
  const float sunH = std::sin(sunAngle);
  const float day = clampf(sunH * 1.8f + 0.18f, 0.0f, 1.0f);
  const float night = 1.0f - day;
  const V3 sunDir = {std::cos(sunAngle) * 0.75f, clampf(sunH, -1.0f, 1.0f),
                     0.35f};
  // Daytime: warm sunlight (dayColor) and a clear bright blue sky (fogColor),
  // matched to the Phnom Penh reference photo. Night values are unchanged.
  const V3 dayColor = {0.10f + 0.98f * day, 0.12f + 0.94f * day,
                       0.22f + 0.66f * day};
  const V3 fogColor = {0.07f + 0.55f * day, 0.09f + 0.72f * day,
                       0.17f + 0.83f * day};
  glClearColor(fogColor.x, fogColor.y, fogColor.z, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  const float aspect = this->aspect();
  M4 proj = matPerspective(game.camFov, aspect, 0.4f, 1600.0f);
  const V3 eye = {game.camX, game.camY, game.camZ};
  const float atY = game.map.roadSurfaceY(game.px, game.pz) + (game.onFoot ? 1.18f : 1.25f);
  const V3 at = {game.px + std::sin(game.camYaw) * 9.0f, atY,
                 game.pz + std::cos(game.camYaw) * 9.0f};
  M4 view = matLookAt(eye, at, {0, 1, 0});
  M4 vp = matMul(proj, view);
  V3 sunPos = v3(game.px, 0.0f, game.pz) + normalize(v3(sunDir.x, std::max(0.35f, sunDir.y), sunDir.z)) * 120.0f;
  M4 lightView = matLookAt(sunPos, v3(game.px, 0.0f, game.pz), v3(0, 1, 0));
  M4 lightProj = matOrtho(-48.0f, 48.0f, -48.0f, 48.0f, 10.0f, 220.0f);
  M4 lightVP = matMul(lightProj, lightView);
  renderShadowPass(game, lightVP);

  // Sky.
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glUseProgram(skyProg_);
  glUniform3f(uSkySun_, sunDir.x, sunDir.y, sunDir.z);
  glUniform1f(uSkyNight_, night);
  glUniform1f(uSkyAspect_, aspect);
  glBindBuffer(GL_ARRAY_BUFFER, fullVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
  glDisableVertexAttribArray(0);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);

  // Ground.
  glUseProgram(groundProg_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, grassTex_ ? grassTex_ : facadeTex_);
  glUniform1i(uGroundGrass_, 0);
  glUniformMatrix4fv(uGroundMvp_, 1, GL_FALSE, vp.m);
  glUniform3f(uGroundCam_, eye.x, eye.y, eye.z);
  glUniform3f(uGroundFogColor_, fogColor.x, fogColor.y, fogColor.z);
  glUniform1f(uGroundFog_, kFogDensity);
  glBindBuffer(GL_ARRAY_BUFFER, groundVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
  glDisableVertexAttribArray(0);

  // Water.
  if (waterVerts_ > 0) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(waterProg_);
    glUniformMatrix4fv(uWaterMvp_, 1, GL_FALSE, vp.m);
    glUniform3f(uWaterCam_, eye.x, eye.y, eye.z);
    glUniform3f(uWaterFogColor_, fogColor.x, fogColor.y, fogColor.z);
    glUniform1f(uWaterFog_, kFogDensity);
    glUniform1f(uWaterTime_, timeSeconds);
    glUniform4f(uWaterPlayer_, game.px, game.pz, game.speed, game.swimming ? 1.0f : 0.0f);
    glBindBuffer(GL_ARRAY_BUFFER, waterVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glDrawArrays(GL_TRIANGLES, 0, waterVerts_);
    glDisableVertexAttribArray(0);
    glDisable(GL_BLEND);
  }

  // Roads, buildings and cars share the textured program.
  glUseProgram(texProg_);
  glUniformMatrix4fv(uTexMvp_, 1, GL_FALSE, vp.m);
  glUniform3f(uTexCam_, eye.x, eye.y, eye.z);
  glUniform3f(uTexFogColor_, fogColor.x, fogColor.y, fogColor.z);
  glUniform1f(uTexFog_, kFogDensity);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(uTexTex_, 0);
  glUniform3f(uTexDay_, dayColor.x, dayColor.y, dayColor.z);
  glUniform1f(uTexNight_, night);
  glUniformMatrix4fv(uTexLightVP_, 1, GL_FALSE, lightVP.m);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, shadowDepthTex_);
  glUniform1i(uTexShadowTex_, 2);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D, asphaltTex_ ? asphaltTex_ : facadeTex_);
  glUniform1i(uTexAsphalt_, 3);
  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D, asphaltNormTex_ ? asphaltNormTex_ : pbrNormTex_);
  glUniform1i(uTexAsphaltNorm_, 4);
  glActiveTexture(GL_TEXTURE0);

  glUniform1f(uTexAlpha_, 0.0f);
  glBindTexture(GL_TEXTURE_2D, facadeTex_);
  if (roadVerts_ > 0) {
    glBindBuffer(GL_ARRAY_BUFFER, roadVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, roadVerts_);
  }
  drawChunks(game);

  glUniform1f(uTexNight_, 0.0f);   // only facades glow at night

  // 3D Trees, Landmarks, Vehicles & Characters are rendered via PBR pass below.

  // Real 3D car & pedestrian shadows are cast by renderShadowPass onto road/grass.
  shadowVerts_.clear();
  if (!shadowVerts_.empty()) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindBuffer(GL_ARRAY_BUFFER, shadowVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(shadowVerts_.size() * sizeof(float)),
                 shadowVerts_.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(shadowVerts_.size() / 8));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }

  glUniform1f(uTexAlpha_, 0.0f);
  glDisableVertexAttribArray(0);
  glDisableVertexAttribArray(1);
  glDisableVertexAttribArray(2);

  // Genuine 3D PBR Pass: Landmarks, Bridges, Power Lines, 3D Trees, Props,
  // 3D Vehicles with animated wheels, and Rigged 3D Characters (LOD0-LOD3).
  drawPbrScene(game, hud, vp, lightVP, night, sunDir, dayColor, fogColor, timeSeconds);

  if (hud.fullMap && minimapVerts_ > 0) {
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(hudProg_);
    glUniform4f(uHudClip_, 0.0f, 0.0f, 0.0f, 0.0f);
    const M4 ident = matIdentity();
    glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, ident.m);
    const float bgQuad[6 * 6] = {
        -1.0f, -1.0f, 0.07f, 0.09f, 0.12f, 0.96f,
         1.0f, -1.0f, 0.07f, 0.09f, 0.12f, 0.96f,
         1.0f,  1.0f, 0.07f, 0.09f, 0.12f, 0.96f,
        -1.0f, -1.0f, 0.07f, 0.09f, 0.12f, 0.96f,
         1.0f,  1.0f, 0.07f, 0.09f, 0.12f, 0.96f,
        -1.0f,  1.0f, 0.07f, 0.09f, 0.12f, 0.96f,
    };
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(bgQuad), bgQuad, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
    glDrawArrays(GL_TRIANGLES, 0, 6);

    const float rx = hud.fullMapRange * aspect;
    const float rz = hud.fullMapRange;
    M4 mm = matOrtho(hud.fullMapCenterX - rx, hud.fullMapCenterX + rx,
                     hud.fullMapCenterZ + rz, hud.fullMapCenterZ - rz, -100.0f, 100.0f);
    glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, mm.m);
    glBindBuffer(GL_ARRAY_BUFFER, minimapVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
    glDrawArrays(GL_TRIANGLES, 0, minimapVerts_);
    glDisable(GL_BLEND);
    glDisableVertexAttribArray(3);
    glDisableVertexAttribArray(0);
    glEnable(GL_DEPTH_TEST);
  }

  // Minimap content (exact match to buildHud circular radar coordinates).
  const int mmPixels = static_cast<int>(std::min(width_, height_) * 0.28f);
  const int mmLeft = static_cast<int>(0.035f * width_);
  const int mmBottom = height_ - mmPixels - static_cast<int>(0.045f * height_);
  if (!hud.fullMap && minimapVerts_ > 0) {
    glViewport(mmLeft, mmBottom, mmPixels, mmPixels);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(hudProg_);
    glUniform4f(uHudClip_, 0.0f, 0.0f, 0.96f, 0.96f);
    const M4 ident = matIdentity();
    glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, ident.m);
    float bgDisc[36 * 3 * 6];
    const float bgRad = 0.96f;
    for (int i = 0; i < 36; i++) {
      const float a0 = 6.2831853f * i / 36.0f;
      const float a1 = 6.2831853f * (i + 1) / 36.0f;
      const float v[3 * 6] = {
          0.0f, 0.0f, 0.11f, 0.14f, 0.16f, 0.88f,
          std::cos(a0) * bgRad, std::sin(a0) * bgRad, 0.11f, 0.14f, 0.16f, 0.88f,
          std::cos(a1) * bgRad, std::sin(a1) * bgRad, 0.11f, 0.14f, 0.16f, 0.88f,
      };
      std::memcpy(&bgDisc[i * 18], v, sizeof(v));
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(bgDisc), bgDisc, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
    glDrawArrays(GL_TRIANGLES, 0, 36 * 3);

    const float r = hud.minimapRange;
    M4 mm = matOrtho(game.px - r, game.px + r, game.pz + r, game.pz - r, -100.0f, 100.0f);
    glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, mm.m);
    glBindBuffer(GL_ARRAY_BUFFER, minimapVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
    glDrawArrays(GL_TRIANGLES, 0, minimapVerts_);
    glDisable(GL_BLEND);
    glDisableVertexAttribArray(3);
    glDisableVertexAttribArray(0);
    glUniform4f(uHudClip_, 0.0f, 0.0f, 0.0f, 0.0f);
    glEnable(GL_DEPTH_TEST);
    glViewport(0, 0, width_, height_);
  }

  // HUD.
  buildHud(game, hud);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(hudProg_);
  glUniform4f(uHudClip_, 0.0f, 0.0f, 0.0f, 0.0f);
  const M4 identity = matIdentity();
  glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, identity.m);
  glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(hudVerts_.size() * sizeof(float)),
               hudVerts_.data(), GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
  glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(hudVerts_.size() / 6));
  glDisableVertexAttribArray(3);
  glDisableVertexAttribArray(0);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace pp
