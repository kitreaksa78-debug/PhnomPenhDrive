#include "render_gl.h"

#include "hud_layout.h"
#include "landmarks.h"

#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "core_math.h"
#include "models.h"

namespace pp {
namespace {

const V3 kSun = {0.44f, 0.62f, 0.35f};
const V3 kFogColor = {0.70f, 0.78f, 0.88f};
const float kFogDensity = 0.00135f;
const float kViewDistance = 520.0f;   // high-detail draw distance for a strong phone

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

// ------------------------------------------------------------- shaders ----

const char* kTexVS = R"GLSL(#version 300 es
in vec3 aPos; in vec2 aUV; in vec3 aTint;
uniform mat4 uMVP;
out vec2 vUV; out vec3 vTint; out vec3 vWorld;
void main() {
  vUV = aUV;
  vTint = aTint;
  vWorld = aPos;
  gl_Position = uMVP * vec4(aPos, 1.0);
})GLSL";

const char* kTexFS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV; in vec3 vTint; in vec3 vWorld;
uniform sampler2D uTex;
uniform vec3 uCam; uniform vec3 uFogColor; uniform float uFog;
uniform float uAlphaTest;
uniform vec3 uDayColor;
uniform float uNight;
uniform vec3 uSunDir;      // ទិសព្រះអាទិត្យ (normalized)
uniform float uBump;       // កម្លាំង relief ពី albedo (normal-map ស្រាល)
uniform float uShine;      // ភាពរលោង (roughness បញ្ច្រាស)
uniform float uSpecK;      // កម្លាំងចាំងពន្លឺ
uniform sampler2D uShadowMap;
uniform mat4 uShadowMvp;
uniform float uShadowTexel;
uniform float uShadowStrength;
out vec4 o;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// Sun shadow from the depth map: 5 taps in a per-pixel rotated cross (soft edges).
float shadowFactor(vec3 n, float ndl) {
  if (uShadowStrength <= 0.0) return 1.0;
  vec4 sc = uShadowMvp * vec4(vWorld, 1.0);
  vec3 sp = sc.xyz / max(sc.w, 1e-4) * 0.5 + 0.5;
  if (sp.x < 0.005 || sp.x > 0.995 || sp.y < 0.005 || sp.y > 0.995 || sp.z > 0.999)
    return 1.0;
  float bias = max(0.0016 * (1.0 - ndl), 0.0005);
  float r = uShadowTexel * 1.6;
  float ang = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831;
  float ca = cos(ang), sa = sin(ang);
  vec2 ax = vec2(ca, sa) * r, ay = vec2(-sa, ca) * r;
  float ref = sp.z - bias;
  float sum = step(ref, texture(uShadowMap, sp.xy).r);
  sum += step(ref, texture(uShadowMap, sp.xy + ax).r);
  sum += step(ref, texture(uShadowMap, sp.xy - ax).r);
  sum += step(ref, texture(uShadowMap, sp.xy + ay).r);
  sum += step(ref, texture(uShadowMap, sp.xy - ay).r);
  // Fade out near the edge of the shadow box so the limit is not a hard line.
  float edge = smoothstep(0.50, 0.33, length(sp.xy - vec2(0.5)));
  return mix(1.0, sum * 0.2, uShadowStrength * edge);   // 1 = lit, 0 = shadow
}
void main() {
  // ធរណីមាត្រពិត + ស្រមោលព្រះអាទិត្យ សម្រាប់គ្រប់វត្ថុ
  vec3 nrm = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
  if (!gl_FrontFacing) nrm = -nrm;
  float ndl = max(dot(nrm, uSunDir), 0.0);
  float shade = 0.86 + 0.34 * ndl;
  float vis = shadowFactor(nrm, ndl);

  vec3 c;
  float flatAlpha = 1.0;
  float emissive = 0.0;
  if (vUV.x < 0.0) {
    c = vTint;                       // untextured geometry (roads, roofs, shadows)
    flatAlpha = clamp(-vUV.y, 0.0, 1.0);
  } else {
    vec4 t = texture(uTex, vUV);
    if (t.a < uAlphaTest) discard;
    c = t.rgb * vTint;
    emissive = t.a;                  // facade atlas: alpha is the lit-window mask

    // ── ពន្លឺតាមធរណីមាត្រពិត + relief មីក្រូពី albedo ──────────────────
    // normal ពី derivative នៃទីតាំងពិភពលោក → ជញ្ជាំង/ដំបូល/គែម មានស្រមោលខុសគ្នា
    float hgt = luma(t.rgb);
    vec3 n = normalize(nrm + vec3(dFdx(hgt), dFdy(hgt), 0.0) * uBump);

    // ស្រមោលបរិវេណ (AO ស្រាល) នៅបាតអគារ — ធ្វើឱយអគារមិនដូចកាត់ស្កុត
    c *= 0.54 + 0.46 * smoothstep(0.0, 4.0, vWorld.y);

    vec3 V = normalize(uCam - vWorld);
    vec3 H = normalize(V + uSunDir);
    float spec = pow(max(dot(n, H), 0.0), uShine);
    c += vec3(1.0, 0.94, 0.82) * spec * uSpecK * (0.30 + 0.70 * ndl) * vis;

    // ភ្លើងបង្អួច/កញ្ចក់: ចាំងតាមមុំមើល (fresnel) — ជំនួយឱយ facade មានជម្រៅ
    float fres = pow(1.0 - clamp(dot(n, V), 0.0, 1.0), 3.0);
    c += vec3(0.52, 0.60, 0.74) * fres * 0.28 * (1.0 - emissive);
  }
  // Wet asphalt at night: flat surfaces mirror the sky at grazing angles,
  // which is what makes a night street read as a wet street.
  {
    float wet = smoothstep(0.72, 0.97, abs(nrm.y));
    vec3 Vw = normalize(uCam - vWorld);
    float fr = pow(1.0 - clamp(abs(dot(nrm, Vw)), 0.0, 1.0), 5.0);
    c += vec3(0.30, 0.42, 0.60) * fr * wet * uNight * 0.85;
  }
  c *= shade;
  // Sky-lit shade: blue ambient instead of a flat black shadow.
  c = mix(c * vec3(0.66, 0.73, 0.92), c, vis);
  c *= uDayColor;
  c += vec3(1.0, 0.76, 0.42) * emissive * uNight * 0.62;
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  c = mix(c, uFogColor, clamp(fog, 0.0, 1.0));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  o = vec4(pow(c, vec3(1.0 / 2.2)), flatAlpha);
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
uniform vec3 uSunDir;
uniform float uNight;
uniform vec3 uSkyColor;
uniform sampler2D uShadowMap; uniform mat4 uShadowMvp;
uniform float uShadowTexel; uniform float uShadowStrength;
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
  // Grass, dry dirt and old paving patches, so the ground is not one flat
  // colour. The fine layer adds blades and gravel at walking distance.
  float fine = noise(p * 24.0) * 0.6 + noise(p * 61.0) * 0.4;
  vec3 grass = mix(vec3(0.13, 0.22, 0.075), vec3(0.24, 0.32, 0.11), fine);
  vec3 dirt = mix(vec3(0.24, 0.19, 0.13), vec3(0.34, 0.28, 0.19), fine);
  vec3 paving = mix(vec3(0.27, 0.27, 0.26), vec3(0.36, 0.35, 0.33), fine);
  vec3 col = mix(grass, dirt, smoothstep(0.34, 0.62, n));
  col = mix(col, paving, smoothstep(0.66, 0.82, n));
  // Paving joints only where the paving patch is.
  vec2 g = abs(fract(p / 3.0) - 0.5);
  float joint = smoothstep(0.44, 0.50, max(g.x, g.y));
  col *= 1.0 - 0.10 * joint * smoothstep(0.66, 0.82, n);
  // Grass blades: short dark strokes, strongest on the grass patches.
  float blades = smoothstep(0.62, 0.95, noise(p * 52.0)) * 0.16 *
                 (1.0 - smoothstep(0.40, 0.60, n));
  col *= 1.0 - blades;
  col *= 0.90 + 0.20 * n;
  // Kerb-like light edge where grass meets paving.
  col += vec3(0.05, 0.05, 0.045) * smoothstep(0.60, 0.66, n) * smoothstep(0.70, 0.66, n);
  // ស្រមោលអគារលើដី (5 taps, rotated)
  {
    float ndl = clamp(uSunDir.y, 0.0, 1.0);
    vec4 sc = uShadowMvp * vec4(vWorld, 1.0);
    vec3 sp = sc.xyz / max(sc.w, 1e-4) * 0.5 + 0.5;
    if (uShadowStrength > 0.0 && sp.x > 0.005 && sp.x < 0.995 && sp.y > 0.005 &&
        sp.y < 0.995 && sp.z < 0.999) {
      float bias = max(0.0018 * (1.0 - ndl), 0.0007);
      float r = uShadowTexel * 1.6;
      float ang = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831;
      float ca = cos(ang), sa = sin(ang);
      vec2 ax = vec2(ca, sa) * r, ay = vec2(-sa, ca) * r;
      float ref = sp.z - bias;
      float sum = step(ref, texture(uShadowMap, sp.xy).r);
      sum += step(ref, texture(uShadowMap, sp.xy + ax).r);
      sum += step(ref, texture(uShadowMap, sp.xy - ax).r);
      sum += step(ref, texture(uShadowMap, sp.xy + ay).r);
      sum += step(ref, texture(uShadowMap, sp.xy - ay).r);
      float edge = smoothstep(0.50, 0.33, length(sp.xy - vec2(0.5)));
      float vis = mix(1.0, sum * 0.2, uShadowStrength * edge);
      col = mix(col * vec3(0.68, 0.75, 0.92), col, vis);
    }
  }
  // Night pavement: unlit concrete falls to a cool, dark tone.
  col *= mix(vec3(1.0), vec3(0.16, 0.18, 0.26), uNight);
  // Wet sheen: at grazing angles the pavement picks up the city glow.
  vec3 Vg = normalize(uCam - vWorld);
  float frg = pow(1.0 - clamp(Vg.y, 0.0, 1.0), 5.0);
  col += uSkyColor * frg * uNight * 0.30;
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
out vec4 o;
float wave(vec2 p) {
  return sin(p.x * 0.35 + uTime * 0.7) * 0.5 + sin(p.y * 0.27 - uTime * 0.45) * 0.5;
}
void main() {
  vec2 p = vWorld.xz;
  float w = wave(p) * 0.5 + wave(p * 2.7 + 11.0) * 0.25;
  vec3 deep = vec3(0.07, 0.16, 0.22);
  vec3 shallow = vec3(0.20, 0.36, 0.40);
  vec3 col = mix(deep, shallow, 0.45 + 0.25 * w);
  col += vec3(0.55, 0.58, 0.52) * pow(clamp(w * 0.5 + 0.5, 0.0, 1.0), 8.0) * 0.5;
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
})GLSL";

const char* kHudVS = R"GLSL(#version 300 es
in vec2 aPos; in vec4 aCol;
uniform mat4 uMVP;
out vec4 vCol;
void main() {
  vCol = aCol;
  gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
})GLSL";

const char* kHudFS = R"GLSL(#version 300 es
precision mediump float;
in vec4 vCol;
out vec4 o;
// x, y, radius in pixels and an on/off flag: the round minimap is cut with it.
uniform vec4 uClip;
void main() {
  if (uClip.w > 0.5 && distance(gl_FragCoord.xy, uClip.xy) > uClip.z) discard;
  o = vCol;
})GLSL";

// Depth-only pass for the sun shadow map.
const char* kShadowVS = R"GLSL(#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
void main() { gl_Position = uMVP * vec4(aPos, 1.0); })GLSL";

const char* kShadowFS = R"GLSL(#version 300 es
precision mediump float;
out vec4 o;
void main() { o = vec4(1.0); })GLSL";

// ---- PBR actor pass: instanced 3D models, bone animation on the GPU --------
const char* kPbrVS = R"GLSL(#version 300 es
in vec3 aPos; in vec2 aUV; in vec3 aNrm; in float aMat; in float aBone; in vec3 aPivot;
in vec4 aModel0; in vec4 aModel1; in vec4 aModel2; in vec4 aModel3;
in vec4 aCol0; in vec4 aCol1; in vec4 aCol2; in vec4 aCol3;
uniform mat4 uVP;
out vec3 vWorld; out vec3 vNrm; out vec2 vUV; out float vMat;
out vec4 vCol0; out vec4 vCol1; out vec4 vCol2; out vec4 vCol3;
vec3 rotX(vec3 p, float a) {
  float c = cos(a), s = sin(a);
  return vec3(p.x, p.y * c - p.z * s, p.y * s + p.z * c);
}
void main() {
  vec3 p = aPos;
  vec3 n = aNrm;
  if (aBone > 0.5) {
    // aCol3.w is the animation phase: walk cycle for limbs, wheel angle for
    // wheels. One scalar covers both because no model has both kinds.
    float ph = aCol3.w;
    float ang = 0.0;
    if (aBone < 1.5) ang = sin(ph) * 0.62;          // left leg
    else if (aBone < 2.5) ang = -sin(ph) * 0.62;    // right leg
    else if (aBone < 3.5) ang = -sin(ph) * 0.48;    // left arm
    else if (aBone < 4.5) ang = sin(ph) * 0.48;     // right arm
    else ang = ph;                                  // wheel spin
    p = rotX(p - aPivot, ang) + aPivot;
    n = rotX(n, ang);
  }
  mat4 M = mat4(aModel0, aModel1, aModel2, aModel3);
  vec4 wp = M * vec4(p, 1.0);
  vWorld = wp.xyz;
  vNrm = mat3(M) * n;
  vUV = aUV;
  vMat = aMat;
  vCol0 = aCol0; vCol1 = aCol1; vCol2 = aCol2; vCol3 = aCol3;
  gl_Position = uVP * wp;
})GLSL";

const char* kPbrFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorld; in vec3 vNrm; in vec2 vUV; in float vMat;
in vec4 vCol0; in vec4 vCol1; in vec4 vCol2; in vec4 vCol3;
uniform sampler2D uAlb; uniform sampler2D uNrmTex; uniform sampler2D uOrm;
uniform vec3 uCam; uniform vec3 uSunDir; uniform vec3 uFogColor;
uniform vec3 uDayColor; uniform vec3 uSkyColor; uniform vec3 uGroundColor;
uniform float uSunI; uniform float uFog; uniform float uNight;
uniform float uShadowTexel; uniform float uShadowStrength;
uniform mat4 uShadowMvp; uniform sampler2D uShadowMap;
out vec4 o;

float shadowFactor(vec3 n, float ndl) {
  if (uShadowStrength <= 0.0) return 1.0;
  vec4 sc = uShadowMvp * vec4(vWorld, 1.0);
  vec3 sp = sc.xyz / max(sc.w, 1e-4) * 0.5 + 0.5;
  if (sp.x < 0.005 || sp.x > 0.995 || sp.y < 0.005 || sp.y > 0.995 || sp.z > 0.999)
    return 1.0;
  float bias = max(0.0018 * (1.0 - ndl), 0.0006);
  float r = uShadowTexel * 1.5;
  float ang = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831;
  float ca = cos(ang), sa = sin(ang);
  vec2 ax = vec2(ca, sa) * r, ay = vec2(-sa, ca) * r;
  float ref = sp.z - bias;
  float sum = step(ref, texture(uShadowMap, sp.xy).r);
  sum += step(ref, texture(uShadowMap, sp.xy + ax).r);
  sum += step(ref, texture(uShadowMap, sp.xy - ax).r);
  sum += step(ref, texture(uShadowMap, sp.xy + ay).r);
  sum += step(ref, texture(uShadowMap, sp.xy - ay).r);
  float edge = smoothstep(0.50, 0.33, length(sp.xy - vec2(0.5)));
  return mix(1.0, sum * 0.2, uShadowStrength * edge);
}

vec2 tileUv(float tile) {
  vec2 uv = vec2(fract(vUV.x) * 0.996 + 0.002, fract(vUV.y) * 0.996 + 0.002);
  return vec2((tile + uv.x) / 6.0, uv.y);
}
float D_GGX(float NoH, float a) {
  float a2 = a * a;
  float d = NoH * NoH * (a2 - 1.0) + 1.0;
  return a2 / (3.14159265 * d * d + 1e-7);
}
float V_Smith(float NoV, float NoL, float a) {
  float a2 = a * a;
  float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
  float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
  return 0.5 / (gv + gl + 1e-5);
}
vec3 F_Schlick(vec3 f0, float u) {
  return f0 + (1.0 - f0) * pow(1.0 - u, 5.0);
}

void main() {
  vec3 N = normalize(vNrm);
  vec3 V = normalize(uCam - vWorld);
  if (dot(N, V) < 0.0) N = -N;   // culling is off, so shade both sides

  // --- material table (metallic / roughness workflow) ---
  float m = vMat;
  vec3 albedo;
  float rough, metal, tile;
  if (m < 0.5) {
    albedo = vCol0.rgb; rough = 0.30; metal = 0.12; tile = 0.0;
  } else if (m < 1.5) {
    albedo = vec3(0.030, 0.042, 0.055); rough = 0.05; metal = 0.0; tile = 0.0;
  } else if (m < 2.5) {
    albedo = vec3(0.045); rough = 0.92; metal = 0.0; tile = 4.0;
  } else if (m < 3.5) {
    albedo = vec3(0.58) * mix(vec3(1.0), vCol0.rgb, 0.25); rough = 0.22; metal = 1.0; tile = 5.0;
  } else if (m < 4.5) {
    albedo = vCol0.rgb; rough = 0.88; metal = 0.0; tile = 1.0;
  } else if (m < 5.5) {
    albedo = vCol1.rgb; rough = 0.58; metal = 0.0; tile = 2.0;
  } else if (m < 6.5) {
    albedo = vCol2.rgb; rough = 0.42; metal = 0.04; tile = 3.0;
  } else if (m < 7.5) {
    albedo = vec3(0.95, 0.94, 0.88); rough = 0.10; metal = 0.0; tile = 0.0;
  } else if (m < 8.5) {
    albedo = vCol3.rgb; rough = 0.28; metal = 0.75; tile = 5.0;
  } else if (m < 9.5) {
    albedo = vCol3.rgb; rough = 0.88; metal = 0.0; tile = 1.0;
  } else {
    albedo = vec3(0.85, 0.05, 0.04); rough = 0.28; metal = 0.0; tile = 0.0;
  }

  vec2 tuv = tileUv(tile);
  vec4 detail = texture(uAlb, tuv);
  vec4 orm = texture(uOrm, tuv);
  // Paint and glass stay smooth; cloth, skin and rubber keep their full grain.
  float dmix = 0.85;
  if (m < 0.5) dmix = 0.40;
  else if (m < 1.5) dmix = 0.10;
  albedo *= mix(vec3(1.0), detail.rgb * 1.09, dmix);
  rough = clamp(rough * (0.80 + 0.35 * orm.g), 0.03, 1.0);
  metal = clamp(metal * (0.75 + 0.45 * orm.b), 0.0, 1.0);
  float ao = orm.r;

  // Tangent frame from screen derivatives, so the normal map needs no
  // precomputed tangents (the meshes are built at run time).
  vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
  vec2 duv1 = dFdx(vUV), duv2 = dFdy(vUV);
  vec3 dp2perp = cross(dp2, N);
  vec3 dp1perp = cross(N, dp1);
  vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
  vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
  float tmax = max(dot(T, T), dot(B, B));
  if (tmax > 1e-10) {
    float inv = inversesqrt(tmax);
    T *= inv; B *= inv;
    vec3 nm = texture(uNrmTex, tuv).xyz * 2.0 - 1.0;
    N = normalize(T * nm.x + B * nm.y + N * nm.z);
  }

  // --- direct sun with shadows ---
  vec3 L = normalize(uSunDir);
  float ndl = max(dot(N, L), 0.0);
  float vis = shadowFactor(N, ndl);
  vec3 F0 = mix(vec3(0.04), albedo, metal);
  float NoV = max(dot(N, V), 1e-3);
  float a = max(rough * rough, 1e-3);
  vec3 H = normalize(V + L);
  float NoH = max(dot(N, H), 0.0);
  float VoH = max(dot(V, H), 0.0);
  float ndlS = max(ndl, 1e-4);
  vec3 spec = F_Schlick(F0, VoH) * D_GGX(NoH, a) * V_Smith(NoV, ndlS, a) *
              (uSunI * vis * ndl);
  vec3 diff = albedo * (1.0 - metal) * (ndl * uSunI * vis / 3.14159265) *
              vec3(1.0, 0.97, 0.92);

  // --- sky / ground ambient (cheap IBL) + AO ---
  vec3 amb = mix(uGroundColor, uSkyColor, N.y * 0.5 + 0.5) * ao;
  // Street lamps above the street: warm light on the upward faces at night.
  amb += vec3(1.0, 0.72, 0.42) * uNight * 0.20 * max(N.y, 0.0);
  diff += albedo * (1.0 - metal) * amb;
  vec3 R = reflect(-V, N);
  vec3 env = mix(uGroundColor, uSkyColor, clamp(R.y * 0.5 + 0.5, 0.0, 1.0));
  vec3 Fr = F_Schlick(F0, NoV) * (1.0 - rough);
  spec += env * Fr * (1.0 + 1.8 * metal) * ao;
  // Glass is almost a mirror at grazing angles: strong sky reflection.
  if (m > 0.5 && m < 1.5) {
    spec += env * (0.05 + 0.95 * pow(1.0 - NoV, 4.0)) * 1.3 * ao;
  }

  vec3 c = diff + spec;
  // Emissive lamps: head light white, tail light red. Stronger at night.
  if (m > 6.5) {
    c += albedo * (0.30 + 3.2 * uNight) * (m > 9.5 ? 1.1 : 0.8);
  }

  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  c = mix(c, uFogColor, clamp(fog, 0.0, 1.0));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  o = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
})GLSL";

// Depth-only version of the actor vertex shader (same bones and instancing).
const char* kActorShadowVS = R"GLSL(#version 300 es
in vec3 aPos; in float aBone; in vec3 aPivot;
in vec4 aModel0; in vec4 aModel1; in vec4 aModel2; in vec4 aModel3;
in vec4 aCol3;
uniform mat4 uVP;
vec3 rotX(vec3 p, float a) {
  float c = cos(a), s = sin(a);
  return vec3(p.x, p.y * c - p.z * s, p.y * s + p.z * c);
}
void main() {
  vec3 p = aPos;
  if (aBone > 0.5) {
    float ph = aCol3.w;
    float ang = 0.0;
    if (aBone < 1.5) ang = sin(ph) * 0.62;
    else if (aBone < 2.5) ang = -sin(ph) * 0.62;
    else if (aBone < 3.5) ang = -sin(ph) * 0.48;
    else if (aBone < 4.5) ang = sin(ph) * 0.48;
    else ang = ph;
    p = rotX(p - aPivot, ang) + aPivot;
  }
  mat4 M = mat4(aModel0, aModel1, aModel2, aModel3);
  gl_Position = uVP * (M * vec4(p, 1.0));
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

  // Phnom Penh at night: warm sodium haze near the horizon.
  float hz = pow(1.0 - clamp(vUV.y, 0.0, 1.0), 5.0);
  col += vec3(1.00, 0.50, 0.16) * hz * uNight * 0.34;
  col += vec3(0.28, 0.18, 0.40) * pow(1.0 - clamp(vUV.y, 0.0, 1.0), 2.2) * uNight * 0.12;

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
  col += vec3(0.30, 0.36, 0.52) * exp(-mr * 16.0) * uNight * 0.22;
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
})GLSL";

// Additive light sprites: pools under street lamps and the glowing lamp heads
// themselves. Drawn only at night, near the player.
const char* kGlowVS = R"GLSL(#version 300 es
in vec3 aPos; in vec2 aUV; in vec4 aCol;
uniform mat4 uMVP;
out vec2 vUV; out vec4 vCol; out vec3 vWorld;
void main() {
  vUV = aUV; vCol = aCol; vWorld = aPos;
  gl_Position = uMVP * vec4(aPos, 1.0);
})GLSL";

const char* kGlowFS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV; in vec4 vCol; in vec3 vWorld;
uniform vec3 uCam; uniform float uFog;
out vec4 o;
void main() {
  vec2 p = vUV * 2.0 - 1.0;
  float r2 = dot(p, p);
  if (r2 > 1.0) discard;
  float a = exp(-r2 * 2.8);
  float d = length(uCam - vWorld);
  float fade = exp(-pow(d * uFog, 2.0) * 1.4);
  o = vec4(vCol.rgb * a * vCol.a * fade, 1.0);
})GLSL";

// ---- imported car pass: mint.gg CC0 GLB meshes, three texture maps --------
const char* kCarVS = R"GLSL(#version 300 es
in vec3 aPos; in vec3 aNrm; in vec2 aUV; in float aWheel;
uniform mat4 uVP; uniform mat4 uModel;
uniform vec3 uWheelC[4]; uniform float uWheelR; uniform float uWheelA;
out vec3 vWorld; out vec3 vNrm; out vec2 vUV;
void main() {
  vec3 p = aPos;
  vec3 n = aNrm;
  // Wheels spin about their own axle, not around the car centre.
  if (aWheel > -0.5) {
    vec3 c = uWheelC[int(aWheel + 0.5)];
    float s = sin(uWheelA), co = cos(uWheelA);
    vec3 q = p - c;
    p = vec3(q.x, q.y * co - q.z * s, q.y * s + q.z * co) + c;
    n = vec3(n.x, n.y * co - n.z * s, n.y * s + n.z * co);
  }
  vec4 wp = uModel * vec4(p, 1.0);
  vWorld = wp.xyz;
  vNrm = mat3(uModel) * aNrm;
  vUV = aUV;
  gl_Position = uVP * wp;
})GLSL";

const char* kCarFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorld; in vec3 vNrm; in vec2 vUV;
uniform sampler2D uAlb; uniform sampler2D uOrm; uniform sampler2D uNrm;
uniform vec3 uCam; uniform vec3 uSunDir; uniform float uSunI;
uniform vec3 uFogColor; uniform float uFog; uniform vec3 uDayColor; uniform float uNight;
out vec4 o;
void main() {
  vec3 albedo = texture(uAlb, vUV).rgb;
  vec3 orm = texture(uOrm, vUV).rgb;
  float rough = clamp(orm.g, 0.06, 1.0);
  float metal = clamp(orm.b, 0.0, 1.0);
  vec3 N = normalize(vNrm);
  vec3 V = normalize(uCam - vWorld);
  if (dot(N, V) < 0.0) N = -N;
  // Tangent frame from screen derivatives, so the normal map needs no tangents.
  vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
  vec2 duv1 = dFdx(vUV), duv2 = dFdy(vUV);
  vec3 T = cross(dp2, N) * duv1.x + cross(N, dp1) * duv2.x;
  vec3 B = cross(dp2, N) * duv1.y + cross(N, dp1) * duv2.y;
  float tmax = max(dot(T, T), dot(B, B));
  if (tmax > 1e-10) {
    float inv = inversesqrt(tmax);
    vec3 nm = texture(uNrm, vUV).xyz * 2.0 - 1.0;
    N = normalize(T * inv * nm.x + B * inv * nm.y + N * nm.z);
  }
  vec3 L = normalize(uSunDir);
  float ndl = max(dot(N, L), 0.0);
  vec3 H = normalize(V + L);
  float NoH = max(dot(N, H), 0.0);
  float NoV = max(dot(N, V), 1e-3);
  float VoH = max(dot(V, H), 0.0);
  float a = max(rough * rough, 1e-3);
  float a2 = a * a;
  float dd = NoH * NoH * (a2 - 1.0) + 1.0;
  float D = a2 / (3.14159265 * dd * dd + 1e-7);
  float k = (rough + 1.0) * (rough + 1.0) / 8.0;
  float G = (NoV / (NoV * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k));
  vec3 F0 = mix(vec3(0.04), albedo, metal);
  vec3 F = F0 + (1.0 - F0) * pow(1.0 - VoH, 5.0);
  vec3 spec = F * D * G / (4.0 * NoV * max(ndl, 1e-4) + 1e-4) * uSunI * ndl;
  vec3 diff = albedo * (1.0 - metal) * uSunI * ndl / 3.14159265;
  // Night: warm ambient plus the street lamps above the car.
  vec3 amb = mix(vec3(0.055, 0.055, 0.065), vec3(0.11, 0.13, 0.19), N.y * 0.5 + 0.5);
  amb += vec3(1.0, 0.72, 0.42) * uNight * 0.22 * max(N.y, 0.0);
  vec3 c = (diff + spec) * uDayColor + albedo * amb;
  // Clearcoat: paint and glass pick up the sky, which reads as glossy metal.
  vec3 R = reflect(-V, N);
  vec3 env = mix(vec3(0.05, 0.05, 0.06), vec3(0.22, 0.28, 0.40), clamp(R.y * 0.5 + 0.5, 0.0, 1.0));
  c += env * F * (1.0 - rough) * (1.0 + 1.5 * metal);
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  c = mix(c, uFogColor, clamp(fog, 0.0, 1.0));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  o = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
})GLSL";
// Instanced CC0 building pass: one draw call per building model, any number of
// instances. This is what lets a street be full of real meshes on a phone GPU.
const char* kCityVS = R"GLSL(#version 300 es
in vec3 aPos; in vec3 aNrm; in vec2 aUV;
in vec4 aModel0; in vec4 aModel1; in vec4 aModel2; in vec4 aModel3;
uniform mat4 uVP;
out vec3 vWorld; out vec3 vNrm; out vec2 vUV;
void main() {
  mat4 M = mat4(aModel0, aModel1, aModel2, aModel3);
  vec4 wp = M * vec4(aPos, 1.0);
  vWorld = wp.xyz;
  vNrm = mat3(M) * aNrm;
  vUV = aUV;
  gl_Position = uVP * wp;
})GLSL";

const char* kCityFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorld; in vec3 vNrm; in vec2 vUV;
uniform sampler2D uAlb; uniform sampler2D uOrm; uniform sampler2D uNrm;
uniform vec3 uCam; uniform vec3 uSunDir; uniform float uSunI;
uniform vec3 uFogColor; uniform float uFog; uniform vec3 uDayColor; uniform float uNight;
uniform int uDepthOnly;
out vec4 o;
void main() {
  if (uDepthOnly == 1) { o = vec4(1.0); return; }
  vec3 albedo = texture(uAlb, vUV).rgb;
  // Lit windows after dark: the albedo of a window pane is the brightest part
  // of these CC0 buildings, so bright texels glow at night.
  float lit = smoothstep(0.50, 0.88, max(albedo.r, max(albedo.g, albedo.b)));
  vec3 nightGlow = albedo * vec3(2.2, 1.7, 1.0) * lit * uNight * 0.55;
  vec3 orm = texture(uOrm, vUV).rgb;
  float rough = clamp(orm.g, 0.06, 1.0);
  float metal = clamp(orm.b, 0.0, 1.0);
  vec3 N = normalize(vNrm);
  vec3 V = normalize(uCam - vWorld);
  if (dot(N, V) < 0.0) N = -N;
  // Tangent frame from screen derivatives, so the normal map needs no tangents.
  vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
  vec2 duv1 = dFdx(vUV), duv2 = dFdy(vUV);
  vec3 T = cross(dp2, N) * duv1.x + cross(N, dp1) * duv2.x;
  vec3 B = cross(dp2, N) * duv1.y + cross(N, dp1) * duv2.y;
  float tmax = max(dot(T, T), dot(B, B));
  if (tmax > 1e-10) {
    float inv = inversesqrt(tmax);
    vec3 nm = texture(uNrm, vUV).xyz * 2.0 - 1.0;
    N = normalize(T * inv * nm.x + B * inv * nm.y + N * nm.z);
  }
  vec3 L = normalize(uSunDir);
  float ndl = max(dot(N, L), 0.0);
  vec3 H = normalize(V + L);
  float NoH = max(dot(N, H), 0.0);
  float NoV = max(dot(N, V), 1e-3);
  float VoH = max(dot(V, H), 0.0);
  float a = max(rough * rough, 1e-3);
  float a2 = a * a;
  float dd = NoH * NoH * (a2 - 1.0) + 1.0;
  float D = a2 / (3.14159265 * dd * dd + 1e-7);
  float k = (rough + 1.0) * (rough + 1.0) / 8.0;
  float G = (NoV / (NoV * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k));
  vec3 F0 = mix(vec3(0.04), albedo, metal);
  vec3 F = F0 + (1.0 - F0) * pow(1.0 - VoH, 5.0);
  vec3 spec = F * D * G / (4.0 * NoV * max(ndl, 1e-4) + 1e-4) * uSunI * ndl;
  vec3 diff = albedo * (1.0 - metal) * uSunI * ndl / 3.14159265;
  // Night: warm ambient plus the street lamps above the car.
  vec3 amb = mix(vec3(0.055, 0.055, 0.065), vec3(0.11, 0.13, 0.19), N.y * 0.5 + 0.5);
  amb += vec3(1.0, 0.72, 0.42) * uNight * 0.22 * max(N.y, 0.0);
  vec3 c = (diff + spec) * uDayColor + albedo * amb + nightGlow;
  // Clearcoat: paint and glass pick up the sky, which reads as glossy metal.
  vec3 R = reflect(-V, N);
  vec3 env = mix(vec3(0.05, 0.05, 0.06), vec3(0.22, 0.28, 0.40), clamp(R.y * 0.5 + 0.5, 0.0, 1.0));
  c += env * F * (1.0 - rough) * (1.0 + 1.5 * metal);
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  c = mix(c, uFogColor, clamp(fog, 0.0, 1.0));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  o = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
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
  glBindAttribLocation(p, 4, "aNrm");
  glBindAttribLocation(p, 5, "aMat");
  glBindAttribLocation(p, 5, "aWheel");   // imported cars: wheel index per vertex
  glBindAttribLocation(p, 6, "aBone");
  glBindAttribLocation(p, 7, "aPivot");
  glBindAttribLocation(p, 8, "aModel0");
  glBindAttribLocation(p, 9, "aModel1");
  glBindAttribLocation(p, 10, "aModel2");
  glBindAttribLocation(p, 11, "aModel3");
  glBindAttribLocation(p, 12, "aCol0");
  glBindAttribLocation(p, 13, "aCol1");
  glBindAttribLocation(p, 14, "aCol2");
  glBindAttribLocation(p, 15, "aCol3");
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

// ------------------------------------------------- CC0 GLB building kinds --
// One slot per kind of building the build pipeline downloads from mint.gg.
// The names match models/city/manifest.txt, written by tools/build_glb_pack.py.
enum CityKind : int {
  CK_NONE = -1, CK_SHOP = 0, CK_HOUSE, CK_APARTMENT, CK_TOWER, CK_TEMPLE,
  CK_MARKET, CK_SCHOOL, CK_INDUSTRIAL, CK_BUILDING, CK_COUNT
};

CityKind cityKindOf(const char* name) {
  static const char* kNames[CK_COUNT] = {"shop",        "house",      "apartment",
                                         "tower",       "temple",     "market",
                                         "school",      "industrial", "building"};
  for (int i = 0; i < CK_COUNT; i++) {
    if (std::strcmp(name, kNames[i]) == 0) return static_cast<CityKind>(i);
  }
  return CK_NONE;
}

// Which cooked model kind fits a map building (see core_map.h BuildingKind).
CityKind cityKindForBuilding(uint8_t bkind, float height) {
  switch (bkind) {
    case BLD_SHOP: return height > 14.0f ? CK_BUILDING : CK_SHOP;
    case BLD_MARKET:
    case BLD_TEMPLE:
    case BLD_SCHOOL:
    case BLD_INDUSTRIAL: return CK_BUILDING;
    case BLD_HOTEL:
    case BLD_APARTMENT: return height > 42.0f ? CK_TOWER : CK_APARTMENT;
    case BLD_GOVERNMENT: return height > 28.0f ? CK_TOWER : CK_APARTMENT;
    case BLD_RESIDENTIAL: return CK_HOUSE;
    default:
      if (height > 40.0f) return CK_TOWER;
      if (height > 14.0f) return CK_APARTMENT;
      return CK_HOUSE;
  }
}

// The landmark table lives in landmarks.h, so main.cpp can drive the PLACE
// button with the same coordinates the renderer draws.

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

bool Renderer::loadTexture(const std::vector<uint8_t>& bytes, unsigned int* tex) {
  if (bytes.size() < 14) { error_ = "texture too small"; return false; }
  if (std::memcmp(bytes.data(), "PPTX0001", 8) != 0) { error_ = "texture bad magic"; return false; }
  uint16_t w = 0, h = 0;
  std::memcpy(&w, bytes.data() + 8, 2);
  std::memcpy(&h, bytes.data() + 10, 2);
  const size_t need = 14 + static_cast<size_t>(w) * h * 4;
  if (w == 0 || h == 0 || bytes.size() < need) { error_ = "texture truncated"; return false; }

  glGenTextures(1, tex);
  glBindTexture(GL_TEXTURE_2D, *tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               bytes.data() + 14);
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  if (maxAniso_ > 1)
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, static_cast<GLfloat>(maxAniso_));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return true;
}

bool Renderer::init(const AssetLoader& loader) {
  texProg_ = linkProgram(kTexVS, kTexFS, &error_);
  groundProg_ = linkProgram(kGroundVS, kGroundFS, &error_);
  waterProg_ = linkProgram(kWaterVS, kWaterFS, &error_);
  hudProg_ = linkProgram(kHudVS, kHudFS, &error_);
  skyProg_ = linkProgram(kSkyVS, kSkyFS, &error_);
  glowProg_ = linkProgram(kGlowVS, kGlowFS, &error_);
  if (!texProg_ || !groundProg_ || !waterProg_ || !hudProg_ || !skyProg_ || !glowProg_)
    return false;

  shadowProg_ = linkProgram(kShadowVS, kShadowFS, &error_);
  pbrProg_ = linkProgram(kPbrVS, kPbrFS, &error_);
  actorShadowProg_ = linkProgram(kActorShadowVS, kShadowFS, &error_);
  carProg_ = linkProgram(kCarVS, kCarFS, &error_);
  cityProg_ = linkProgram(kCityVS, kCityFS, &error_);
  if (!shadowProg_ || !pbrProg_ || !actorShadowProg_ || !carProg_ || !cityProg_)
    return false;

  uTexMvp_ = glGetUniformLocation(texProg_, "uMVP");
  uTexTex_ = glGetUniformLocation(texProg_, "uTex");
  uTexCam_ = glGetUniformLocation(texProg_, "uCam");
  uTexFog_ = glGetUniformLocation(texProg_, "uFog");
  uTexFogColor_ = glGetUniformLocation(texProg_, "uFogColor");
  uTexAlpha_ = glGetUniformLocation(texProg_, "uAlphaTest");
  uTexDay_ = glGetUniformLocation(texProg_, "uDayColor");
  uTexNight_ = glGetUniformLocation(texProg_, "uNight");
  uGroundMvp_ = glGetUniformLocation(groundProg_, "uMVP");
  uGroundCam_ = glGetUniformLocation(groundProg_, "uCam");
  uGroundFog_ = glGetUniformLocation(groundProg_, "uFog");
  uGroundFogColor_ = glGetUniformLocation(groundProg_, "uFogColor");
  uWaterMvp_ = glGetUniformLocation(waterProg_, "uMVP");
  uWaterCam_ = glGetUniformLocation(waterProg_, "uCam");
  uWaterTime_ = glGetUniformLocation(waterProg_, "uTime");
  uWaterFog_ = glGetUniformLocation(waterProg_, "uFog");
  uWaterFogColor_ = glGetUniformLocation(waterProg_, "uFogColor");
  uHudMvp_ = glGetUniformLocation(hudProg_, "uMVP");
  uHudClip_ = glGetUniformLocation(hudProg_, "uClip");
  uSkySun_ = glGetUniformLocation(skyProg_, "uSunDir");
  uSkyAspect_ = glGetUniformLocation(skyProg_, "uAspect");
  uSkyNight_ = glGetUniformLocation(skyProg_, "uNight");
  uGroundNight_ = glGetUniformLocation(groundProg_, "uNight");
  uGroundSky_ = glGetUniformLocation(groundProg_, "uSkyColor");
  uGlowMvp_ = glGetUniformLocation(glowProg_, "uMVP");
  uGlowCam_ = glGetUniformLocation(glowProg_, "uCam");
  uGlowFog_ = glGetUniformLocation(glowProg_, "uFog");
  uTexShadowMap_ = glGetUniformLocation(texProg_, "uShadowMap");
  uTexShadowMvp_ = glGetUniformLocation(texProg_, "uShadowMvp");
  uTexShadowTexel_ = glGetUniformLocation(texProg_, "uShadowTexel");
  uTexShadowStrength_ = glGetUniformLocation(texProg_, "uShadowStrength");
  uGroundSun_ = glGetUniformLocation(groundProg_, "uSunDir");
  uGroundShadowMap_ = glGetUniformLocation(groundProg_, "uShadowMap");
  uGroundShadowMvp_ = glGetUniformLocation(groundProg_, "uShadowMvp");
  uGroundShadowTexel_ = glGetUniformLocation(groundProg_, "uShadowTexel");
  uGroundShadowStrength_ = glGetUniformLocation(groundProg_, "uShadowStrength");
  uPbrVp_ = glGetUniformLocation(pbrProg_, "uVP");
  uPbrCam_ = glGetUniformLocation(pbrProg_, "uCam");
  uPbrSun_ = glGetUniformLocation(pbrProg_, "uSunDir");
  uPbrSunI_ = glGetUniformLocation(pbrProg_, "uSunI");
  uPbrFog_ = glGetUniformLocation(pbrProg_, "uFog");
  uPbrFogColor_ = glGetUniformLocation(pbrProg_, "uFogColor");
  uPbrDay_ = glGetUniformLocation(pbrProg_, "uDayColor");
  uPbrSky_ = glGetUniformLocation(pbrProg_, "uSkyColor");
  uPbrGround_ = glGetUniformLocation(pbrProg_, "uGroundColor");
  uPbrNight_ = glGetUniformLocation(pbrProg_, "uNight");
  uPbrShadowMap_ = glGetUniformLocation(pbrProg_, "uShadowMap");
  uPbrShadowMvp_ = glGetUniformLocation(pbrProg_, "uShadowMvp");
  uPbrShadowTexel_ = glGetUniformLocation(pbrProg_, "uShadowTexel");
  uPbrShadowStrength_ = glGetUniformLocation(pbrProg_, "uShadowStrength");
  uPbrAlb_ = glGetUniformLocation(pbrProg_, "uAlb");
  uPbrNrm_ = glGetUniformLocation(pbrProg_, "uNrmTex");
  uPbrOrm_ = glGetUniformLocation(pbrProg_, "uOrm");
  uActorShadowVp_ = glGetUniformLocation(actorShadowProg_, "uVP");
  uCarVp_ = glGetUniformLocation(carProg_, "uVP");
  uCarModel_ = glGetUniformLocation(carProg_, "uModel");
  uCarAlb_ = glGetUniformLocation(carProg_, "uAlb");
  uCarOrm_ = glGetUniformLocation(carProg_, "uOrm");
  uCarNrm_ = glGetUniformLocation(carProg_, "uNrm");
  uCarCam_ = glGetUniformLocation(carProg_, "uCam");
  uCarSun_ = glGetUniformLocation(carProg_, "uSunDir");
  uCarSunI_ = glGetUniformLocation(carProg_, "uSunI");
  uCarFog_ = glGetUniformLocation(carProg_, "uFog");
  uCarFogColor_ = glGetUniformLocation(carProg_, "uFogColor");
  uCarDay_ = glGetUniformLocation(carProg_, "uDayColor");
  uCarNight_ = glGetUniformLocation(carProg_, "uNight");
  uCarWheelC_ = glGetUniformLocation(carProg_, "uWheelC");
  uCarWheelR_ = glGetUniformLocation(carProg_, "uWheelR");
  uCarWheelA_ = glGetUniformLocation(carProg_, "uWheelA");
  uCityVp_ = glGetUniformLocation(cityProg_, "uVP");
  uCityAlb_ = glGetUniformLocation(cityProg_, "uAlb");
  uCityOrm_ = glGetUniformLocation(cityProg_, "uOrm");
  uCityNrm_ = glGetUniformLocation(cityProg_, "uNrm");
  uCityCam_ = glGetUniformLocation(cityProg_, "uCam");
  uCitySun_ = glGetUniformLocation(cityProg_, "uSunDir");
  uCitySunI_ = glGetUniformLocation(cityProg_, "uSunI");
  uCityFog_ = glGetUniformLocation(cityProg_, "uFog");
  uCityFogColor_ = glGetUniformLocation(cityProg_, "uFogColor");
  uCityDay_ = glGetUniformLocation(cityProg_, "uDayColor");
  uCityNight_ = glGetUniformLocation(cityProg_, "uNight");
  uCityDepth_ = glGetUniformLocation(cityProg_, "uDepthOnly");

  // Anisotropic filtering keeps facades sharp at grazing angles.
  maxAniso_ = 1;
  {
    const char* exts = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (exts && std::strstr(exts, "GL_EXT_texture_filter_anisotropic")) {
      GLfloat an = 1.0f;
      glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &an);
      maxAniso_ = an >= 16.0f ? 16 : (an >= 8.0f ? 8 : (an >= 4.0f ? 4 : 1));
    }
  }
  initShadowMap();   // shadowOk_ stays false if the driver rejects the depth target

  std::vector<uint8_t> bytes;
  if (!loader("tex/facade_atlas.pptex", bytes)) { error_ = "missing facade atlas"; return false; }
  if (!loadTexture(bytes, &facadeTex_)) return false;
  bytes.clear();
  if (!loader("tex/tree.pptex", bytes)) { error_ = "missing tree sprite"; return false; }
  if (!loadTexture(bytes, &treeTex_)) return false;
  bytes.clear();
  // Palms for the avenues. Optional: fall back to the tree sprite if absent.
  palmTex_ = treeTex_;
  if (loader("tex/palm.pptex", bytes) && loadTexture(bytes, &palmTex_)) {
    // loaded
  } else {
    palmTex_ = treeTex_;
  }
  bytes.clear();

  // Sentinel-2 vegetation grid (tools/fetch_sentinel.py). Optional: without it
  // the city keeps only the trees that line the roads.
  if (loader("veg.bin", bytes) && bytes.size() > 56) {
    const uint8_t* h = bytes.data();
    uint32_t ver = 0, nx = 0, nz = 0;
    std::memcpy(&ver, h + 8, 4);
    std::memcpy(&nx, h + 12, 4);
    std::memcpy(&nz, h + 16, 4);
    float x0 = 0, z0 = 0, z1 = 0, cell = 20.0f;
    std::memcpy(&x0, h + 36, 4);
    std::memcpy(&z0, h + 44, 4);
    std::memcpy(&z1, h + 48, 4);
    std::memcpy(&cell, h + 52, 4);
    const uint64_t cells = static_cast<uint64_t>(nx) * nz;
    if (std::memcmp(h, "PPVEG001", 8) == 0 && ver == 1 && nx > 0 && nz > 0 &&
        nx < 20000 && nz < 20000 && bytes.size() >= 56 + cells && cell > 0.5f) {
      veg_.assign(h + 56, h + 56 + static_cast<size_t>(cells));
      vegX0_ = x0;
      vegZ0_ = z0;
      vegCell_ = cell;
      vegNX_ = static_cast<int>(nx);
      vegNZ_ = static_cast<int>(nz);
      vegLoaded_ = true;
      std::printf("veg grid %ux%u cells, %.0f m\n", nx, nz, cell);
      (void)z1;
    }
  }
  bytes.clear();
  // PBR maps for the 3D actors: albedo detail, normal map, AO/rough/metal.
  if (!loader("tex/pbr_albedo.pptex", bytes)) { error_ = "missing pbr albedo"; return false; }
  if (!loadTexture(bytes, &pbrAlb_)) return false;
  bytes.clear();
  if (!loader("tex/pbr_normal.pptex", bytes)) { error_ = "missing pbr normal"; return false; }
  if (!loadTexture(bytes, &pbrNrm_)) return false;
  bytes.clear();
  if (!loader("tex/pbr_orm.pptex", bytes)) { error_ = "missing pbr orm"; return false; }
  if (!loadTexture(bytes, &pbrOrm_)) return false;

  glGenBuffers(1, &groundVbo_);
  glGenBuffers(1, &fullVbo_);
  glGenBuffers(1, &hudVbo_);
  glGenBuffers(1, &minimapVbo_);
  glGenBuffers(1, &treeVbo_);
  glGenBuffers(1, &shadowVbo_);
  glGenBuffers(1, &instVbo_);
  glGenBuffers(1, &glowVbo_);
  glGenBuffers(1, &cityInstVbo_);
  if (!buildActorMeshes()) return false;
  loadImportedModels(loader);   // optional: the game still runs without them
  makeExplosionTexture();

  const float groundQuad[3 * 4] = {
      -3500.0f, 0.0f, -3500.0f,
       3500.0f, 0.0f, -3500.0f,
       3500.0f, 0.0f,  3500.0f,
      -3500.0f, 0.0f,  3500.0f,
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

bool Renderer::initShadowMap() {
  shadowOk_ = false;
  uShadowMvp_ = glGetUniformLocation(shadowProg_, "uMVP");
  GLint prevFbo = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

  glGenTextures(1, &shadowTex_);
  glBindTexture(GL_TEXTURE_2D, shadowTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, shadowSize_, shadowSize_, 0,
               GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenFramebuffers(1, &shadowFbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex_, 0);
  const GLenum none = GL_NONE;
  glDrawBuffers(1, &none);
  shadowOk_ = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
  return shadowOk_;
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
  if (hudVbo_) glDeleteBuffers(1, &hudVbo_);
  if (minimapVbo_) glDeleteBuffers(1, &minimapVbo_);
  if (treeVbo_) glDeleteBuffers(1, &treeVbo_);
  if (glowVbo_) glDeleteBuffers(1, &glowVbo_);
  if (shadowVbo_) glDeleteBuffers(1, &shadowVbo_);
  if (instVbo_) glDeleteBuffers(1, &instVbo_);
  for (ActorMesh& am : meshes_) {
    if (am.vbo) glDeleteBuffers(1, &am.vbo);
  }
  meshes_.clear();
  if (facadeTex_) glDeleteTextures(1, &facadeTex_);
  if (palmTex_ && palmTex_ != treeTex_) glDeleteTextures(1, &palmTex_);
  if (treeTex_) glDeleteTextures(1, &treeTex_);
  if (expTex_) glDeleteTextures(1, &expTex_);
  if (pbrAlb_) glDeleteTextures(1, &pbrAlb_);
  if (pbrNrm_) glDeleteTextures(1, &pbrNrm_);
  if (pbrOrm_) glDeleteTextures(1, &pbrOrm_);
  if (shadowTex_) glDeleteTextures(1, &shadowTex_);
  if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
  if (shadowProg_) glDeleteProgram(shadowProg_);
  if (pbrProg_) glDeleteProgram(pbrProg_);
  if (actorShadowProg_) glDeleteProgram(actorShadowProg_);
  if (glowProg_) glDeleteProgram(glowProg_);
  if (carProg_) glDeleteProgram(carProg_);
  for (ImportedModel& im : imported_) {
    if (im.vbo) glDeleteBuffers(1, &im.vbo);
    if (im.ibo) glDeleteBuffers(1, &im.ibo);
    if (im.wibo) glDeleteBuffers(1, &im.wibo);
    if (im.wvbo) glDeleteBuffers(1, &im.wvbo);
    if (im.alb) glDeleteTextures(1, &im.alb);
    if (im.orm) glDeleteTextures(1, &im.orm);
    if (im.nrm) glDeleteTextures(1, &im.nrm);
  }
  imported_.clear();
  shadowProg_ = pbrProg_ = actorShadowProg_ = glowProg_ = carProg_ = 0;
  shadowFbo_ = shadowTex_ = 0;
  shadowOk_ = false;
  roadVbo_ = waterVbo_ = groundVbo_ = fullVbo_ = hudVbo_ = minimapVbo_ = 0;
  treeVbo_ = shadowVbo_ = instVbo_ = glowVbo_ = 0;
  facadeTex_ = treeTex_ = palmTex_ = pbrAlb_ = pbrNrm_ = pbrOrm_ = 0;
}

void Renderer::resize(int width, int height) {
  width_ = width > 0 ? width : 1;
  height_ = height > 0 ? height : 1;
}

// --------------------------------------------------------- static meshes ----

bool Renderer::buildStaticGeometry(const Game& game) {
  // Decide which buildings draw a downloaded CC0 mesh before the chunks are
  // baked, because those buildings leave the procedural path.
  planCityModels(game.map);
  planLandmarks(game.map);
  planParkedVehicles(game.map);
  planStreetFurniture(game.map);
  const MapData& map = game.map;

  // Roads as ribbons.
  Mesh roads;
  for (size_t ri = 0; ri < map.roads.size(); ri++) {
    const Road& rd = map.roads[ri];
    const float half = map.roadWidth(rd.cls) * 0.5f;
    const V3 tint = roadTint(rd.cls);
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      float dx = b.x - a.x, dz = b.z - a.z;
      const float len = std::hypot(dx, dz);
      if (len < 0.3f) continue;
      dx /= len; dz /= len;
      const float nx = -dz * half, nz = dx * half;
      const float y = 0.06f;
      roads.tri(a.x + nx, y, a.z + nz, -1, -1, a.x - nx, y, a.z - nz, -1, -1,
                b.x - nx, y, b.z - nz, -1, -1, tint.x, tint.y, tint.z);
      roads.tri(a.x + nx, y, a.z + nz, -1, -1, b.x - nx, y, b.z - nz, -1, -1,
                b.x + nx, y, b.z + nz, -1, -1, tint.x, tint.y, tint.z);

      // Pavement on both sides. Without it every house stood on bare ground.
      {
        const float ux = -dz, uz = dx;
        const float walk = 2.1f;
        const float py2 = 0.085f;
        const V3 pv = {0.48f, 0.47f, 0.44f};
        for (int s = -1; s <= 1; s += 2) {
          const float x0 = a.x + ux * half * s, z0 = a.z + uz * half * s;
          const float x1 = b.x + ux * half * s, z1 = b.z + uz * half * s;
          const float q0 = a.x + ux * (half + walk) * s;
          const float r0 = a.z + uz * (half + walk) * s;
          const float q1 = b.x + ux * (half + walk) * s;
          const float r1 = b.z + uz * (half + walk) * s;
          roads.tri(x0, py2, z0, -1, -1, q0, py2, r0, -1, -1, q1, py2, r1, -1, -1, pv.x,
                    pv.y, pv.z);
          roads.tri(x0, py2, z0, -1, -1, q1, py2, r1, -1, -1, x1, py2, z1, -1, -1, pv.x,
                    pv.y, pv.z);
          // Kerb: a darker lip right at the road edge.
          roads.tri(x0, py2 + 0.004f, z0, -1, -1, x1, py2 + 0.004f, z1, -1, -1,
                    x1 + ux * 0.28f * s, py2 + 0.004f, z1 + uz * 0.28f * s, -1, -1, 0.44f,
                    0.44f, 0.42f);
          roads.tri(x0, py2 + 0.004f, z0, -1, -1,
                    x1 + ux * 0.28f * s, py2 + 0.004f, z1 + uz * 0.28f * s, -1, -1,
                    x0 + ux * 0.28f * s, py2 + 0.004f, z0 + uz * 0.28f * s, -1, -1, 0.44f,
                    0.44f, 0.42f);
        }
      }

      // centre dashes on the wider roads
      if (rd.cls <= ROAD_TERTIARY) {
        const float dashStep = 9.0f;
        for (float s = 0; s < len; s += dashStep) {
          const float s0 = s, s1 = std::min(len, s + 3.4f);
          const float x0 = a.x + dx * s0, z0 = a.z + dz * s0;
          const float x1 = a.x + dx * s1, z1 = a.z + dz * s1;
          const float w = 0.20f;
          roads.tri(x0 - nx / half * w, y + 0.012f, z0 - nz / half * w, -1, -1,
                    x1 - nx / half * w, y + 0.012f, z1 - nz / half * w, -1, -1,
                    x1 + nx / half * w, y + 0.012f, z1 + nz / half * w, -1, -1,
                    0.82f, 0.78f, 0.62f);
          roads.tri(x0 - nx / half * w, y + 0.012f, z0 - nz / half * w, -1, -1,
                    x1 + nx / half * w, y + 0.012f, z1 + nz / half * w, -1, -1,
                    x0 + nx / half * w, y + 0.012f, z0 + nz / half * w, -1, -1,
                    0.82f, 0.78f, 0.62f);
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

  // Minimap: thin bright road ribbons in world space.
  std::vector<float> mm;
  auto push = [&](float x, float y, float r, float g, float b, float a) {
    mm.push_back(x); mm.push_back(y);
    mm.push_back(r); mm.push_back(g); mm.push_back(b); mm.push_back(a);
  };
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
    // This building draws a downloaded GLB model instead of a procedural box.
    if (index < replacedBuilding_.size() && replacedBuilding_[index]) return;
    px.clear();
    pz.clear();

    float cxs = 0, czs = 0;
    float bminX = 1e30f, bmaxX = -1e30f, bminZ = 1e30f, bmaxZ = -1e30f;
    float polyArea2 = 0.0f;   // twice the footprint area, signed
    for (uint32_t k = 0; k < n; k++) {
      const RoadPt& p = map.buildPts[b.firstPt + k];
      const RoadPt& q = map.buildPts[b.firstPt + (k + 1) % n];
      px.push_back(p.x);
      pz.push_back(p.z);
      cxs += p.x;
      czs += p.z;
      bminX = std::min(bminX, p.x);
      bmaxX = std::max(bmaxX, p.x);
      bminZ = std::min(bminZ, p.z);
      bmaxZ = std::max(bmaxZ, p.z);
      polyArea2 += p.x * q.z - q.x * p.z;
    }
    cxs /= n;
    czs /= n;
    polyArea2 = std::fabs(polyArea2);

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
    const float shadeBase = blockTint(index);
    const float height = clampf(b.height, 3.0f, 132.0f);  // ទិន្នន័យ OSM ខ្លះខ្ពស់ខុស → ក្លាយជា "ភ្នំ" ក្នុងក្រុង
    const bool isTemple = b.kind == BLD_TEMPLE;
    const bool isShop = b.kind == BLD_SHOP || b.kind == BLD_MARKET;

    // Most Phnom Penh buildings are low shophouses and houses with a pitched
    // roof, not flat boxes. A low, roughly rectangular footprint gets a real
    // hip roof with an overhang; towers keep the flat roof and its parapet.
    const float bbX = bmaxX - bminX, bbZ = bmaxZ - bminZ;
    const float bbArea = bbX * bbZ;
    const float footArea = std::max(1.0f, polyArea2 * 0.5f);
    // A flat roof is needed for a place where the player can walk on top and
    // for markets and warehouses, which really do have flat roofs.
    const bool pitched = !isTemple && b.kind != BLD_MARKET &&
                         b.kind != BLD_INDUSTRIAL && b.kind != BLD_GOVERNMENT &&
                         height <= 13.5f && bbX > 1.5f && bbZ > 1.5f &&
                         bbArea < 1.7f * footArea;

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
              kMetal = 13, kSigns = 14, kCurtain = 15;
    // Some towers are built as glass curtain walls instead of solid walls.
    const bool glassTower = !isTemple && !isShop && height > 16.0f && ((hh >> 9) & 1u);

    // Vertical wall face pushed `off` metres along the outward normal.
    auto face = [&](float wx0, float wz0, float wx1, float wz1, float y0, float y1,
                    float nx, float nz, float off, int t, float lt) {
      float u0, v0, u1, v1;
      tileUV(t, &u0, &v0, &u1, &v1);
      const float ax0 = wx0 + nx * off, az0 = wz0 + nz * off;
      const float ax1 = wx1 + nx * off, az1 = wz1 + nz * off;
      mesh.tri(ax0, y0, az0, u0, v0, ax1, y0, az1, u1, v0, ax1, y1, az1, u1, v1, lt,
               lt, lt);
      mesh.tri(ax0, y0, az0, u0, v0, ax1, y1, az1, u1, v1, ax0, y1, az0, u0, v1, lt,
               lt, lt);
    };
    // Horizontal strip from the wall plane out to `off` at height y.
    auto ledge = [&](float wx0, float wz0, float wx1, float wz1, float y, float nx,
                     float nz, float off, int t, float lt) {
      float u0, v0, u1, v1;
      tileUV(t, &u0, &v0, &u1, &v1);
      const float au = (u0 + u1) * 0.5f, av = (v0 + v1) * 0.5f;
      const float ax1 = wx1 + nx * off, az1 = wz1 + nz * off;
      const float ax0 = wx0 + nx * off, az0 = wz0 + nz * off;
      mesh.tri(wx0, y, wz0, au, av, wx1, y, wz1, au, av, ax1, y, az1, au, av, lt, lt, lt);
      mesh.tri(wx0, y, wz0, au, av, ax1, y, az1, au, av, ax0, y, az0, au, av, lt, lt, lt);
    };
    // Horizontal quad from four world corners.
    auto cap = [&](float cx0, float cz0, float cx1, float cz1, float y, int t,
                   float lt) {
      float u0, v0, u1, v1;
      tileUV(t, &u0, &v0, &u1, &v1);
      const float au = (u0 + u1) * 0.5f, av = (v0 + v1) * 0.5f;
      mesh.tri(cx0, y, cz0, au, av, cx1, y, cz0, au, av, cx1, y, cz1, au, av, lt, lt, lt);
      mesh.tri(cx0, y, cz0, au, av, cx1, y, cz1, au, av, cx0, y, cz1, au, av, lt, lt, lt);
    };

    const int floors =
        static_cast<int>(clampf(std::floor(height / 3.2f + 0.5f), 1.0f, 34.0f));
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
        // Ground floor: a shopfront on every building. Low plinth, a tall glass
        // front that glows after dark, then an illuminated sign band.
        if (fh > 1.2f && !isTemple) {
          const float band = clampf(fh * 0.30f, 0.55f, 1.05f);
          const float gLo = 0.30f;
          const float gHi = std::max(gLo + 0.4f, fh - band);
          face(sx0, sz0, sx1, sz1, 0.0f, gLo, nx, nz, 0.0f, kConcrete, light * 0.90f);
          face(sx0, sz0, sx1, sz1, gLo, gHi, nx, nz, -0.16f, kGlass, light);
          // Sign colour varies per building, so a street does not repeat.
          const float signTint = 0.78f + 0.34f * static_cast<float>((hh >> 17) & 3u) / 3.0f;
          face(sx0, sz0, sx1, sz1, gHi, fh, nx, nz, 0.06f, kSigns, light * signTint);
          ledge(sx0, sz0, sx1, sz1, gHi, nx, nz, 0.06f, kTrim, lightTop);
          // Awning over the pavement: every shop in the market streets has one.
          if (isShop || ((hh >> 11) & 3u) != 0u) {
            const float ay = fh + 0.04f;
            face(sx0, sz0, sx1, sz1, ay, ay + 0.34f, nx, nz, 1.70f, kTrim, light * 0.88f);
            ledge(sx0, sz0, sx1, sz1, ay + 0.34f, nx, nz, 1.70f, kTrim, lightTop);
            ledge(sx0, sz0, sx1, sz1, ay, nx, nz, 1.70f, kTrim, lightDown);
          }
        }
        for (int f = 0; f < floors; f++) {
          const float y0 = f * fh;
          const float y1 = y0 + fh;
          if (f == 0 && !isTemple) continue;   // the shopfront above covers it
          const float winLo = y0 + 0.38f;
          const float winHi = y1 - 0.44f;
          // Flush plinth below the window band.
          face(sx0, sz0, sx1, sz1, y0, winLo, nx, nz, 0.0f, kConcrete, light * 0.90f);
          // Window band, recessed 0.18 m: real depth at every floor.
          if (winHi - winLo > 0.25f) {
            face(sx0, sz0, sx1, sz1, winLo, winHi, nx, nz, -0.18f,
                 glassTower ? kCurtain : tile, light);
          }
          // Cornice slab: the protruding edge GTA buildings all have.
          face(sx0, sz0, sx1, sz1, winHi, y1, nx, nz, 0.22f, kTrim, light * 0.84f);
          ledge(sx0, sz0, sx1, sz1, y1, nx, nz, 0.22f, kTrim, lightTop);
          ledge(sx0, sz0, sx1, sz1, winHi, nx, nz, 0.22f, kTrim, lightDown);
          // Street-face details that every Phnom Penh apartment block has:
          // a balcony slab with a low rail, or a wall air-con condenser.
          if (!glassTower && !isTemple && fh > 2.6f) {
            const float by = y0 + fh * 0.26f;
            if (((hh >> (3 + (f & 7))) & 3u) == 0u) {
              ledge(sx0, sz0, sx1, sz1, by, nx, nz, 1.05f, kConcrete, lightTop);
              face(sx0, sz0, sx1, sz1, by, by + 0.42f, nx, nz, 1.03f, kTrim,
                   light * 0.92f);
            } else if (((hh >> (7 + (f & 7))) & 3u) == 0u) {
              face(sx0, sz0, sx1, sz1, winLo, winLo + 0.62f, nx, nz, 0.42f, kMetal,
                   light * 0.95f);
              ledge(sx0, sz0, sx1, sz1, winLo + 0.62f, nx, nz, 0.42f, kMetal, lightTop);
            }
          }
        }
      }

      // Roof parapet: a real lip around every flat roof.
      if (!pitched) {
        const float ph = std::min(1.0f, std::max(0.45f, fh * 0.28f));
        face(wx0, wz0, wx1, wz1, height, height + ph, nx, nz, 0.0f, kTrim, light * 0.95f);
        ledge(wx0, wz0, wx1, wz1, height + ph, nx, nz, 0.26f, kTrim, lightTop);
        ledge(wx0, wz0, wx1, wz1, height + ph, nx, nz, -0.26f, kTrim, lightTop);
      }
    }

    // Pitched roof over the whole footprint: two long slopes, two hip ends,
    // an overhang past the walls and a deeper pitch on narrow houses.
    if (pitched) {
      const float ov = 0.55f;
      const float rx0 = bminX - ov, rx1 = bmaxX + ov;
      const float rz0 = bminZ - ov, rz1 = bmaxZ + ov;
      const float rw = rx1 - rx0, rd = rz1 - rz0;
      const float rise = clampf(std::min(rw, rd) * 0.30f, 0.9f, 3.8f);
      const float ry = height + rise;
      const bool ridgeX = rw >= rd;   // ridge runs along the longer side
      float ax, az, bx, bz;           // the two ridge ends
      if (ridgeX) {
        const float inset = std::min(rd * 0.5f, rw * 0.45f);
        ax = rx0 + inset; az = (rz0 + rz1) * 0.5f;
        bx = rx1 - inset; bz = az;
      } else {
        const float inset = std::min(rw * 0.5f, rd * 0.45f);
        ax = (rx0 + rx1) * 0.5f; az = rz0 + inset;
        bx = ax; bz = rz1 - inset;
      }
      // Half the roofs are red clay tile, half are the corrugated metal that
      // most Cambodian shophouses use.
      const int roofTile = ((hh >> 21) & 1u) ? kMetal : kRoof;
      float ru0, rv0, ru1, rv1;
      tileUV(roofTile, &ru0, &rv0, &ru1, &rv1);
      const float rl = (0.70f + 0.30f * std::max(0.0f, kSun.y)) * shadeBase;
      // Roof colour: red clay tile, rusted sheet metal and blue-grey metal are
      // the three roofs a Phnom Penh street really has.
      float rr = 1.0f, rg = 1.0f, rb = 1.0f;
      switch ((hh >> 13) % 5u) {
        case 0: rr = 1.00f; rg = 0.52f; rb = 0.38f; break;   // terracotta
        case 1: rr = 0.86f; rg = 0.36f; rb = 0.30f; break;   // dark clay tile
        case 2: rr = 0.62f; rg = 0.40f; rb = 0.32f; break;   // rusted metal
        case 3: rr = 0.55f; rg = 0.62f; rb = 0.72f; break;   // blue-grey metal
        default: rr = 0.70f; rg = 0.69f; rb = 0.64f; break;  // weathered sheet
      }
      const float rcr = rl * rr, rcg = rl * rg, rcb = rl * rb;
      auto roofQuad = [&](float ex0, float ez0, float gx0, float gz0,
                          float ex1, float ez1, float gx1, float gz1) {
        const float len = std::hypot(ex1 - ex0, ez1 - ez0);
        const int segs = static_cast<int>(clampf(std::ceil(len / 4.0f), 1.0f, 12.0f));
        for (int s = 0; s < segs; s++) {
          const float t0 = static_cast<float>(s) / segs;
          const float t1 = static_cast<float>(s + 1) / segs;
          const float a0x = ex0 + (ex1 - ex0) * t0, a0z = ez0 + (ez1 - ez0) * t0;
          const float a1x = ex0 + (ex1 - ex0) * t1, a1z = ez0 + (ez1 - ez0) * t1;
          const float b0x = gx0 + (gx1 - gx0) * t0, b0z = gz0 + (gz1 - gz0) * t0;
          const float b1x = gx0 + (gx1 - gx0) * t1, b1z = gz0 + (gz1 - gz0) * t1;
          mesh.tri(a0x, height, a0z, ru0, rv0, a1x, height, a1z, ru1, rv0,
                   b1x, ry, b1z, ru1, rv1, rcr, rcg, rcb);
          mesh.tri(a0x, height, a0z, ru0, rv0, b1x, ry, b1z, ru1, rv1,
                   b0x, ry, b0z, ru0, rv1, rcr, rcg, rcb);
        }
      };
      auto roofTri = [&](float ex0, float ez0, float ex1, float ez1, float pxr,
                         float pzr) {
        mesh.tri(ex0, height, ez0, ru0, rv0, ex1, height, ez1, ru1, rv0, pxr, ry,
                 pzr, (ru0 + ru1) * 0.5f, rv1, rcr, rcg, rcb);
      };
      if (ridgeX) {
        roofQuad(rx0, rz1, ax, az, rx1, rz1, bx, bz);   // south slope
        roofQuad(rx1, rz0, bx, bz, rx0, rz0, ax, az);   // north slope
        roofTri(rx0, rz0, rx0, rz1, ax, az);            // west hip end
        roofTri(rx1, rz1, rx1, rz0, bx, bz);            // east hip end
      } else {
        roofQuad(rx0, rz0, ax, az, rx0, rz1, bx, bz);   // west slope
        roofQuad(rx1, rz1, bx, bz, rx1, rz0, ax, az);   // east slope
        roofTri(rx0, rz0, rx1, rz0, ax, az);            // north hip end
        roofTri(rx1, rz1, rx0, rz1, bx, bz);            // south hip end
      }
    }

    // Roof deck.
    std::vector<int> tris;
    triangulate(px, pz, &tris);
    if (!isTemple && !pitched) {
      float u0, v0, u1, v1;
      tileUV(kRoof, &u0, &v0, &u1, &v1);
      for (size_t t = 0; t + 2 < tris.size(); t += 3) {
        for (int c = 0; c < 3; c++) {
          const int i = tris[t + c];
          mesh.vert(px[i], height, pz[i], (u0 + u1) * 0.5f, (v0 + v1) * 0.5f,
                    lightTop, lightTop * 0.99f, lightTop * 0.97f);
        }
      }
    }

    // Roof clutter so the skyline is not perfectly flat.
    const uint32_t prop = (hh >> 7) & 3u;
    if (!isTemple && !pitched) {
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

void Renderer::collectChunks(const Game& game) {
  drawnChunks_ = 0;
  drawnBuildings_ = 0;
  visible_.clear();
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

      visible_.push_back(VisibleChunk{c.vbo, c.vertices});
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

// The chunk list is drawn twice: first into the shadow map, then on screen.
void Renderer::drawVisibleChunks(bool withUv) {
  for (const VisibleChunk& c : visible_) {
    if (!c.vbo || c.vertices <= 0) continue;
    glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    if (withUv) {
      glEnableVertexAttribArray(1);
      glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
      glEnableVertexAttribArray(2);
      glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
    }
    glDrawArrays(GL_TRIANGLES, 0, c.vertices);
  }
}

namespace {

M4 actorMatrix(float x, float y, float z, float heading) {
  M4 M = matRotY(heading);
  M.m[12] = x;
  M.m[13] = y;
  M.m[14] = z;
  return M;
}

// Airliner transform: heading plus a bank roll about the forward axis.
M4 planeMatrix(const Plane& p) {
  const float h = p.heading;
  const float cr = std::cos(p.bank), sr = std::sin(p.bank);
  const float fx = std::sin(h), fz = std::cos(h);
  const float rx = std::cos(h), rz = -std::sin(h);
  M4 M{};
  M.m[0] = rx * cr;
  M.m[1] = sr;
  M.m[2] = rz * cr;
  M.m[3] = 0;
  M.m[4] = -rx * sr;
  M.m[5] = cr;
  M.m[6] = -rz * sr;
  M.m[7] = 0;
  M.m[8] = fx;
  M.m[9] = 0;
  M.m[10] = fz;
  M.m[11] = 0;
  M.m[12] = p.x;
  M.m[13] = p.height;
  M.m[14] = p.z;
  M.m[15] = 1;
  return M;
}

}  // namespace

// Builds the GPU copy of every procedural model once, at start-up.
bool Renderer::buildActorMeshes() {
  meshes_.assign(kVehicleVariants + kPedVariants + kPlaneVariants + kPlayerVariants,
                 ActorMesh{});
  MeshData md;
  int totalVerts = 0;
  auto upload = [&](int index) {
    ActorMesh& am = meshes_[index];
    glGenBuffers(1, &am.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, am.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(md.v.size() * sizeof(float)),
                 md.v.data(), GL_STATIC_DRAW);
    am.verts = static_cast<int>(md.vertCount());
    totalVerts += am.verts;
  };
  for (int i = 0; i < kVehicleVariants; i++) {
    buildVehicleMesh(i, &md);
    upload(i);
  }
  for (int i = 0; i < kPedVariants; i++) {
    buildPedMesh(i, &md);
    upload(kVehicleVariants + i);
  }
  for (int i = 0; i < kPlaneVariants; i++) {
    buildPlaneMesh(i, &md);
    upload(kVehicleVariants + kPedVariants + i);
  }
  playerMesh_ = kVehicleVariants + kPedVariants + kPlaneVariants;
  for (int i = 0; i < kPlayerVariants; i++) {
    buildPlayerMesh(i, &md);
    upload(playerMesh_ + i);
  }
  groupStart_.assign(meshes_.size() + 1, 0);
  groupCount_.assign(meshes_.size(), 0);
  instances_.reserve(520);
  ordered_.reserve(520);
  if (totalVerts <= 0) {
    error_ = "actor meshes empty";
    return false;
  }
  return true;
}

void Renderer::buildActorInstances(const Game& game) {
  instances_.clear();
  auto push = [&](int mesh, const M4& M, const Palette& pal, float phase) {
    ActorInstance in;
    in.mesh = mesh;
    std::memcpy(in.m, M.m, sizeof(in.m));
    in.col0[0] = pal.paint[0];
    in.col0[1] = pal.paint[1];
    in.col0[2] = pal.paint[2];
    in.col0[3] = 1.0f;
    in.col1[0] = pal.skin[0];
    in.col1[1] = pal.skin[1];
    in.col1[2] = pal.skin[2];
    in.col1[3] = 1.0f;
    in.col2[0] = pal.hair[0];
    in.col2[1] = pal.hair[1];
    in.col2[2] = pal.hair[2];
    in.col2[3] = 1.0f;
    in.col3[0] = pal.trim[0];
    in.col3[1] = pal.trim[1];
    in.col3[2] = pal.trim[2];
    in.col3[3] = phase;
    instances_.push_back(in);
  };
  auto wrap = [](float a) {
    a = std::fmod(a, 6.2831853f);
    return a < 0.0f ? a + 6.2831853f : a;
  };

  // Player car and the surrounding traffic. When the imported mint.gg car is
  // on screen it replaces the procedural one.
  if (!playerImported_) {
    const VehicleSpec& sp = vehicleSpec(game.model);
    Palette pal = vehiclePalette(game.model);
    pal.paint[0] = 0.95f;
    pal.paint[1] = 0.38f;
    pal.paint[2] = 0.02f;
    push(game.model, actorMatrix(game.carX, 0.0f, game.carZ, game.carHeading), pal,
         wrap(game.distanceDriven / sp.wheelR));
  }
  for (size_t ci = 0; ci < game.traffic.size(); ci++) {
    const TrafficCar& c = game.traffic[ci];
    if (ci < trafficImported_.size() && trafficImported_[ci]) continue;   // imported mesh path
    const float dx = c.x - game.camX, dz = c.z - game.camZ;
    if (dx * dx + dz * dz > 330.0f * 330.0f) continue;
    const VehicleSpec& sp = vehicleSpec(c.model);
    push(c.model, actorMatrix(c.x, 0.0f, c.z, c.heading), vehiclePalette(c.model),
         wrap(game.elapsed * c.speed / sp.wheelR));
  }

  // A driver in every car near the camera. Cambodia drives on the right seat,
  // so the figure sits to the right of the car centre.
  for (size_t ci = 0; ci < game.traffic.size(); ci++) {
    const TrafficCar& c = game.traffic[ci];
    const float dx = c.x - game.camX, dz = c.z - game.camZ;
    if (dx * dx + dz * dz > 130.0f * 130.0f) continue;
    const int v = static_cast<int>((ci * 37u + 11u) % static_cast<unsigned>(kPedVariants));
    const float rx = std::cos(c.heading), rz = -std::sin(c.heading);
    const float seatX = c.x + rx * 0.33f + std::sin(c.heading) * 0.12f;
    const float seatZ = c.z + rz * 0.33f + std::cos(c.heading) * 0.12f;
    const M4 seat = matMul(actorMatrix(seatX, 0.30f, seatZ, c.heading),
                           matScale(v3(0.62f, 0.62f, 0.62f)));
    push(kVehicleVariants + v, seat, pedPalette(v), 0.0f);
  }

  // Pedestrians: instanced 3D people with animated legs and arms.
  for (const Pedestrian& p : game.peds) {
    const float dx = p.x - game.camX, dz = p.z - game.camZ;
    if (dx * dx + dz * dz > 190.0f * 190.0f) continue;
    push(kVehicleVariants + p.variant, actorMatrix(p.x, 0.0f, p.z, p.heading),
         pedPalette(p.variant), p.phase);
  }

  // The player on foot: his own body mesh, not a pedestrian clone.
  if (game.onFoot && playerMesh_ > 0) {
    // Style 0: dark tee, blue jeans, black hair. Style 1: white tee.
    Palette pal;
    const bool white = game.playerVariant == 1;
    pal.paint[0] = white ? 0.88f : 0.11f;
    pal.paint[1] = white ? 0.89f : 0.13f;
    pal.paint[2] = white ? 0.90f : 0.20f;
    pal.skin[0] = 0.64f; pal.skin[1] = 0.47f; pal.skin[2] = 0.35f;
    pal.trim[0] = 0.19f; pal.trim[1] = 0.25f; pal.trim[2] = 0.42f;   // jeans
    pal.hair[0] = 0.035f; pal.hair[1] = 0.032f; pal.hair[2] = 0.030f;
    const float y = game.swimming ? -0.45f : game.jumpY;
    push(playerMesh_ + (white ? 1 : 0),
         actorMatrix(game.px, y, game.pz, game.heading), pal, game.walkPhase);
  }

  // Airliners circling the city.
  for (const Plane& p : game.planes) {
    push(kVehicleVariants + kPedVariants + p.variant, planeMatrix(p),
         vehiclePalette(3 + p.variant), 0.0f);
  }
}

// One instanced draw per model variant that is on screen. The instance data is
// packed with a counting sort so each variant is a single glDrawArraysInstanced.
void Renderer::drawActorInstances(const M4& vp, bool shadowPass, const V3& eye,
                                  const V3& sunN, const V3& fogColor, float day,
                                  float night, float shadowStrength, const M4& lightVp,
                                  float sunI) {
  drawnActors_ = 0;
  drawnGroups_ = 0;
  if (instances_.empty() || meshes_.empty()) return;

  const int meshCount = static_cast<int>(meshes_.size());
  const int n = static_cast<int>(instances_.size());
  groupStart_.assign(meshCount + 1, 0);
  for (const ActorInstance& in : instances_) groupStart_[in.mesh + 1]++;
  for (int i = 0; i < meshCount; i++) groupStart_[i + 1] += groupStart_[i];

  ordered_.resize(n);
  {
    std::vector<int> cursor(groupStart_.begin(), groupStart_.end() - 1);
    for (const ActorInstance& in : instances_) ordered_[cursor[in.mesh]++] = in;
  }

  instData_.resize(static_cast<size_t>(n) * 32);
  for (int i = 0; i < n; i++) {
    float* d = &instData_[static_cast<size_t>(i) * 32];
    const ActorInstance& r = ordered_[i];
    std::memcpy(d, r.m, 16 * sizeof(float));
    std::memcpy(d + 16, r.col0, 4 * sizeof(float));
    std::memcpy(d + 20, r.col1, 4 * sizeof(float));
    std::memcpy(d + 24, r.col2, 4 * sizeof(float));
    std::memcpy(d + 28, r.col3, 4 * sizeof(float));
  }
  glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(instData_.size() * sizeof(float)),
               instData_.data(), GL_DYNAMIC_DRAW);

  if (shadowPass) {
    glUseProgram(actorShadowProg_);
    glUniformMatrix4fv(uActorShadowVp_, 1, GL_FALSE, vp.m);
  } else {
    glUseProgram(pbrProg_);
    glUniformMatrix4fv(uPbrVp_, 1, GL_FALSE, vp.m);
    glUniform3f(uPbrCam_, eye.x, eye.y, eye.z);
    glUniform3f(uPbrSun_, sunN.x, sunN.y, sunN.z);
    glUniform1f(uPbrSunI_, sunI);
    glUniform1f(uPbrFog_, kFogDensity);
    glUniform3f(uPbrFogColor_, fogColor.x, fogColor.y, fogColor.z);
    glUniform1f(uPbrNight_, night);
    glUniformMatrix4fv(uPbrShadowMvp_, 1, GL_FALSE, lightVp.m);
    glUniform1f(uPbrShadowTexel_, 1.0f / static_cast<float>(shadowSize_));
    glUniform1f(uPbrShadowStrength_, shadowStrength);
    // Sky-light ambient: bright blue above, warm grey bounce from the ground.
    // At night the street lights lift the ambient a little, so cars and
    // people stay readable. Warm, like sodium lamps.
    const V3 sky = {0.07f + 0.48f * day, 0.065f + 0.58f * day, 0.11f + 0.78f * day};
    const V3 ground = {0.075f + 0.17f * day, 0.060f + 0.16f * day, 0.050f + 0.15f * day};
    glUniform3f(uPbrSky_, sky.x, sky.y, sky.z);
    glUniform3f(uPbrGround_, ground.x, ground.y, ground.z);
    glUniform1i(uPbrAlb_, 0);
    glUniform1i(uPbrNrm_, 1);
    glUniform1i(uPbrOrm_, 2);
    glUniform1i(uPbrShadowMap_, 3);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, pbrAlb_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, pbrNrm_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, pbrOrm_);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);
  }

  const GLsizei meshStride = kMeshStride * static_cast<GLsizei>(sizeof(float));
  const GLsizei instStride = 32 * static_cast<GLsizei>(sizeof(float));
  int groups = 0;
  for (int mesh = 0; mesh < meshCount; mesh++) {
    const int start = groupStart_[mesh];
    const int count = groupStart_[mesh + 1] - start;
    if (count <= 0) continue;
    const ActorMesh& am = meshes_[mesh];
    if (!am.vbo || am.verts <= 0) continue;
    glBindBuffer(GL_ARRAY_BUFFER, am.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, meshStride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, meshStride,
                          reinterpret_cast<void*>(24));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, meshStride,
                          reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, meshStride,
                          reinterpret_cast<void*>(32));
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, meshStride,
                          reinterpret_cast<void*>(36));
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 3, GL_FLOAT, GL_FALSE, meshStride,
                          reinterpret_cast<void*>(40));

    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    const size_t base = static_cast<size_t>(start) * instStride;
    for (int c = 0; c < 4; c++) {
      glEnableVertexAttribArray(8 + c);
      glVertexAttribPointer(8 + c, 4, GL_FLOAT, GL_FALSE, instStride,
                            reinterpret_cast<void*>(base + c * 16));
      glVertexAttribDivisor(8 + c, 1);
    }
    for (int c = 0; c < 4; c++) {
      glEnableVertexAttribArray(12 + c);
      glVertexAttribPointer(12 + c, 4, GL_FLOAT, GL_FALSE, instStride,
                            reinterpret_cast<void*>(base + 64 + c * 16));
      glVertexAttribDivisor(12 + c, 1);
    }
    glDrawArraysInstanced(GL_TRIANGLES, 0, am.verts, count);
    groups++;
  }
  for (int i = 4; i <= 15; i++) {
    glDisableVertexAttribArray(i);
    glVertexAttribDivisor(i, 0);
  }
  glDisableVertexAttribArray(0);
  glDisableVertexAttribArray(1);
  glActiveTexture(GL_TEXTURE0);
  drawnActors_ = n;
  drawnGroups_ = groups;
}

void Renderer::buildTreeList(const MapData& map) {
  trees_.clear();
  treesBuilt_ = true;
  uint32_t seed = 2463534242u;
  auto rnd = [&seed]() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (seed & 0xFFFFFF) / 16777215.0f;
  };

  // Coarse mask of paved areas so trees never end up in the middle of the road.
  float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
  for (const RoadPt& p : map.roadPts) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minZ = std::min(minZ, p.z);
    maxZ = std::max(maxZ, p.z);
  }
  const float cell = 5.0f;
  if (maxX > minX && maxZ > minZ) {
    const int nx = static_cast<int>((maxX - minX) / cell) + 1;
    const int nz = static_cast<int>((maxZ - minZ) / cell) + 1;
    roadMask_.assign(static_cast<size_t>(nx) * nz, 0);
    maskX_ = minX;
    maskZ_ = minZ;
    maskNX_ = nx;
    maskNZ_ = nz;
    for (const Road& rd : map.roads) {
      if (rd.cls > ROAD_TERTIARY) continue;
      const float half = map.roadWidth(rd.cls) * 0.5f + 1.5f;
      const int reach = static_cast<int>(half / cell);
      for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
        const RoadPt& a = map.roadPts[rd.firstPt + k];
        const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
        const float len = std::hypot(b.x - a.x, b.z - a.z);
        const int steps = static_cast<int>(len / 4.0f) + 1;
        for (int i = 0; i <= steps; i++) {
          const float t = static_cast<float>(i) / steps;
          const float x = a.x + (b.x - a.x) * t;
          const float z = a.z + (b.z - a.z) * t;
          const int cx = static_cast<int>((x - minX) / cell);
          const int cz = static_cast<int>((z - minZ) / cell);
          for (int dz = -reach; dz <= reach; dz++) {
            for (int dx = -reach; dx <= reach; dx++) {
              const int px2 = cx + dx, pz2 = cz + dz;
              if (px2 < 0 || pz2 < 0 || px2 >= nx || pz2 >= nz) continue;
              roadMask_[static_cast<size_t>(pz2) * nx + px2] = 1;
            }
          }
        }
      }
    }
  }

  auto onPavement = [&](float x, float z) {
    if (roadMask_.empty()) return false;
    const int cx = static_cast<int>((x - maskX_) / cell);
    const int cz = static_cast<int>((z - maskZ_) / cell);
    if (cx < 0 || cz < 0 || cx >= maskNX_ || cz >= maskNZ_) return false;
    return roadMask_[static_cast<size_t>(cz) * maskNX_ + cx] != 0;
  };

  for (const Road& rd : map.roads) {
    if (rd.cls > ROAD_SECONDARY) continue;          // only the tree-lined avenues
    const float half = map.roadWidth(rd.cls) * 0.5f;
    int side = 1;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      const float dx = b.x - a.x, dz = b.z - a.z;
      const float len = std::hypot(dx, dz);
      if (len < 6.0f) continue;
      const float ux = dx / len, uz = dz / len;
      const float nx = -uz, nz = ux;
      for (float s = 4.0f; s < len - 2.0f; s += 20.0f) {
        const float jitter = (rnd() - 0.5f) * 3.0f;
        const float off = half + 4.6f + rnd() * 2.4f + jitter * 0.4f;
        const float x = a.x + ux * s + nx * off * side;
        const float z = a.z + uz * s + nz * off * side;
        // Palms line the big avenues, as in Phnom Penh; side streets keep
        // broad-leaf shade trees.
        const bool palm = rd.cls <= ROAD_PRIMARY;
        const float treeH = palm ? 9.0f + rnd() * 4.5f : 6.2f + rnd() * 3.6f;
        if (onPavement(x, z)) { side = -side; continue; }
        trees_.push_back({x, z, treeH, palm});
        side = -side;
        if (trees_.size() >= 40000) break;   // keep room for the satellite trees
      }
    }
  }

  // Trees the satellite sees. Every 20 m cell of the Sentinel-2 grid holds a
  // NDVI value; a high value means plants, so a tree goes there. This puts
  // trees in parks, temple yards and gardens, not only along the avenues.
  if (vegLoaded_ && !veg_.empty()) {
    auto insideBuilding = [&](float x, float z) {
      bool hit = false;
      map.grid.query(x, z, 8.0f, [&](uint32_t bi) {
        if (hit || bi >= map.buildings.size()) return;
        const Building& b = map.buildings[bi];
        if (pointInPolygon(map.buildPts, b.firstPt, b.ptCount, x, z)) hit = true;
      });
      return hit;
    };
    for (int cz = 0; cz < vegNZ_; cz++) {
      for (int cx = 0; cx < vegNX_; cx++) {
        const uint8_t v = veg_[static_cast<size_t>(cz) * vegNX_ + cx];
        if (v < 150) continue;   // roofs, roads and bare soil
        const float p = (v - 150) / 105.0f * 0.45f;
        if (rnd() > p) continue;
        const float x = vegX0_ + (cx + 0.15f + rnd() * 0.7f) * vegCell_;
        const float z = vegZ0_ + (cz + 0.15f + rnd() * 0.7f) * vegCell_;
        if (onPavement(x, z)) continue;
        if (insideBuilding(x, z)) continue;
        const bool palm = rnd() < 0.22f;
        const float treeH = palm ? 8.5f + rnd() * 5.0f : 5.5f + rnd() * 4.5f;
        trees_.push_back({x, z, treeH, palm});
        if (trees_.size() >= 90000) break;
      }
    }
  }

  std::printf("trees: %zu (satellite grid: %s)\n", trees_.size(),
              vegLoaded_ ? "yes" : "no");
}

void Renderer::buildTreeVertices(const Game& game) {
  treeVerts_.clear();
  palmVerts_.clear();
  if (!treesBuilt_) buildTreeList(game.map);
  if (trees_.empty()) return;

  // Billboard right vector from the camera heading.
  float fx = game.px - game.camX, fz = game.pz - game.camZ;
  const float fl = std::hypot(fx, fz);
  if (fl < 0.001f) return;
  fx /= fl;
  fz /= fl;
  const float rx = -fz, rz = fx;

  const float maxD2 = 360.0f * 360.0f;
  for (const TreeInst& t : trees_) {
    const float dx = t.x - game.camX, dz = t.z - game.camZ;
    const float d2 = dx * dx + dz * dz;
    if (d2 > maxD2) continue;
    if (dx * fx + dz * fz < -6.0f) continue;   // behind the camera
    const float w = t.h * (t.palm ? 0.55f : 0.78f) * 0.5f;
    const float hw = t.h * 0.5f;
    const float cx = t.x, cz = t.z;
    // two triangles, v=0 at the base and v=1 at the top of the sprite
    const float x0 = cx - rx * w, z0 = cz - rz * w;
    const float x1 = cx + rx * w, z1 = cz + rz * w;
    std::vector<float>& dst = t.palm ? palmVerts_ : treeVerts_;
    auto v = [&](float x, float y, float z, float u, float vv, float shade) {
      dst.push_back(x);
      dst.push_back(y);
      dst.push_back(z);
      dst.push_back(u);
      dst.push_back(vv);
      dst.push_back(shade);
      dst.push_back(shade);
      dst.push_back(shade * 0.96f);
    };
    // Slight tint per tree, so a row of trees is not one flat colour.
    const float shade =
        0.78f + std::fabs(std::sin(t.x * 0.37f + t.z * 0.61f)) * 0.20f;
    v(x0, 0.0f, z0, 0.0f, 0.0f, shade);
    v(x1, 0.0f, z1, 1.0f, 0.0f, shade);
    v(x1, t.h, z1, 1.0f, 1.0f, shade);
    v(x0, 0.0f, z0, 0.0f, 0.0f, shade);
    v(x1, t.h, z1, 1.0f, 1.0f, shade);
    v(x0, t.h, z0, 0.0f, 1.0f, shade);
    (void)hw;
  }
}

// ------------------------------------------------------------------ cars ---

bool Renderer::loadImportedModels(const AssetLoader& loader) {
  struct Def {
    std::string name;
    float length;
    bool isBuilding;
    int cityKind;   // CityKind slot for buildings, -1 cars, -2 tree, -3 palm, -4 prop
    bool streamed = false;   // loads only when the camera comes close
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;   // cooked mesh size in metres
    float targetH = 0.0f;    // real height in metres, 0 = pick one by kind
  };
  loader_ = loader;   // keep the asset reader for models streamed later
  std::vector<Def> defs = {
      {"sport", 4.45f, false, -1}, {"sedan", 4.65f, false, -1},
      {"suv", 4.55f, false, -1}, {"van", 4.95f, false, -1},
      {"tuktuk", 2.75f, false, -1}};

  // Buildings cooked from CC0 GLBs. tools/build_glb_pack.py writes this list
  // at build time, so the game picks up whatever the fetch step downloaded
  // without a single line of C++ changing.
  {
    std::vector<uint8_t> mb;
    if (loader("models/city/manifest.txt", mb) && !mb.empty()) {
      const std::string text(mb.begin(), mb.end());
      size_t pos = 0;
      while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        char nameBuf[160] = {0};
        char kindBuf[32] = {0};
        float sx = 0.0f, sy = 0.0f, sz = 0.0f, th = 0.0f;
        const int got = std::sscanf(line.c_str(), "%159s %31s %f %f %f %f", nameBuf, kindBuf,
                                    &sx, &sy, &sz, &th);
        if (got < 5) continue;
        if (got < 6) th = 0.0f;
        int slot = -1;
        if (std::strcmp(kindBuf, "tree") == 0) slot = -2;
        else if (std::strcmp(kindBuf, "palm") == 0) slot = -3;
        else if (std::strcmp(kindBuf, "prop") == 0) slot = -4;
        else {
          const CityKind ck = cityKindOf(kindBuf);
          if (ck == CK_NONE) continue;
          slot = static_cast<int>(ck);
        }
        defs.push_back({std::string("city/") + nameBuf, 0.0f, slot >= 0, slot, true, sx, sy, sz, th});
      }
    }
  }

  // Real cars and motorbikes cooked from the CC0 catalogue. Same build step as
  // the buildings above, so a build can ship more of them without a C++ edit.
  {
    std::vector<uint8_t> cb;
    if (loader("models/city/cars.txt", cb) && !cb.empty()) {
      const std::string text(cb.begin(), cb.end());
      size_t pos = 0;
      while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        char nameBuf[160] = {0};
        float len = 0.0f;
        if (std::sscanf(line.c_str(), "%159s %f", nameBuf, &len) != 2) continue;
        if (!(len > 0.5f && len < 20.0f)) len = 4.5f;
        defs.push_back({std::string("city/") + nameBuf, len, false, -1});
      }
    }
  }

  auto loadTex = [&](const std::string& path, unsigned int* out) {
    std::vector<uint8_t> bytes;
    if (!loader(path.c_str(), bytes)) return false;
    return loadTexture(bytes, out);
  };

  // Least-squares circle (Kasa fit) through the tyre points, in the (z, y) plane.
  auto fitCircle = [](const float* vf, const std::vector<uint32_t>& sel, float* cz,
                      float* cy, float* r) {
    const size_t n = sel.size();
    if (n < 8) return false;
    double Sz = 0, Sy = 0, Szz = 0, Szy = 0, Syy = 0, Sz3 = 0, Sy3 = 0, Szyy = 0,
           Szzy = 0, Sb = 0;
    for (uint32_t i : sel) {
      const double y = vf[i * 8 + 1], z = vf[i * 8 + 2];
      Sz += z;
      Sy += y;
      Szz += z * z;
      Szy += z * y;
      Syy += y * y;
      Sz3 += z * z * z;
      Sy3 += y * y * y;
      Szyy += z * y * y;
      Szzy += z * z * y;
      Sb += z * z + y * y;
    }
    const double M00 = 4 * Szz, M01 = 4 * Szy, M02 = 2 * Sz;
    const double M11 = 4 * Syy, M12 = 2 * Sy, M22 = static_cast<double>(n);
    const double b0 = 2 * (Sz3 + Szyy), b1 = 2 * (Szzy + Sy3), b2 = Sb;
    const double det = M00 * (M11 * M22 - M12 * M12) - M01 * (M01 * M22 - M12 * M02) +
                       M02 * (M01 * M12 - M11 * M02);
    if (std::fabs(det) < 1e-12) return false;
    const double a = (b0 * (M11 * M22 - M12 * M12) - M01 * (b1 * M22 - M12 * b2) +
                      M02 * (b1 * M12 - M11 * b2)) / det;
    const double b = (M00 * (b1 * M22 - M12 * b2) - b0 * (M01 * M22 - M12 * M02) +
                      M02 * (M01 * b2 - b1 * M02)) / det;
    const double c = (M00 * (M11 * b2 - b1 * M12) - M01 * (M01 * b2 - b1 * M02) +
                      b0 * (M01 * M12 - M11 * M02)) / det;
    *cz = static_cast<float>(a);
    *cy = static_cast<float>(b);
    *r = static_cast<float>(std::sqrt(std::max(c + a * a + b * b, 0.0)));
    return true;
  };

  for (const Def& def : defs) {
    const std::string base = std::string("models/") + def.name;
    if (def.streamed) {
      // Buildings, trees and props: remember the size only, so planning needs
      // no GPU memory. The buffers arrive when the camera comes near them.
      ImportedModel m;
      m.name = def.name;
      m.isBuilding = def.cityKind >= 0;
      m.kind = def.cityKind;
      m.meshHeight = std::max(def.sy, 0.2f);
      m.meshSpanX = std::max(def.sx, 0.2f);
      m.meshSpanZ = std::max(def.sz, 0.2f);
      m.meshLength = std::max({def.sx, def.sy, def.sz});
      if (m.meshLength < 0.2f) m.meshLength = 1.0f;
      m.meshMinY = 0.0f;
      m.targetH = def.targetH;
      m.resident = false;
      imported_.push_back(m);
      if (!m.isBuilding) furnitureModels_.push_back(static_cast<int>(imported_.size()) - 1);
      continue;
    }
    std::vector<uint8_t> bytes;
    if (!loader((base + ".ppmesh").c_str(), bytes)) continue;
    if (bytes.size() < 16 || std::memcmp(bytes.data(), "PPME0001", 8) != 0) continue;
    uint32_t verts = 0, idxs = 0;
    std::memcpy(&verts, bytes.data() + 8, 4);
    std::memcpy(&idxs, bytes.data() + 12, 4);
    const size_t need = 16 + static_cast<size_t>(verts) * 32 + static_cast<size_t>(idxs) * 4;
    if (verts == 0 || idxs == 0 || bytes.size() < need) continue;

    const float* vf = reinterpret_cast<const float*>(bytes.data() + 16);
    const uint32_t* vi = reinterpret_cast<const uint32_t*>(
        bytes.data() + 16 + static_cast<size_t>(verts) * 32);
    bool idxOk = true;
    for (uint32_t i = 0; i < idxs && idxOk; i++) idxOk = vi[i] < verts;
    if (!idxOk) continue;

    ImportedModel m;
    m.name = def.name;
    m.length = def.length;
    m.isBuilding = def.isBuilding;
    m.kind = def.cityKind;
    float xlo = 1e9f, xhi = -1e9f, zlo = 1e9f, zhi = -1e9f, ylo = 1e9f,
          yhi = -1e9f;
    for (uint32_t i = 0; i < verts; i++) {
      const float x = vf[i * 8 + 0], z = vf[i * 8 + 2], y = vf[i * 8 + 1];
      xlo = std::min(xlo, x);
      xhi = std::max(xhi, x);
      zlo = std::min(zlo, z);
      zhi = std::max(zhi, z);
      ylo = std::min(ylo, y);
      yhi = std::max(yhi, y);
    }
    const float xr = xhi - xlo, yr = yhi - ylo, zr = zhi - zlo;
    m.meshLength = std::max({xr, yr, zr});
    if (m.meshLength < 0.2f) m.meshLength = 1.0f;
    m.meshMinY = ylo;
    m.meshHeight = std::max(yr, 0.2f);
    m.meshSpanX = std::max(xr, 0.2f);
    m.meshSpanZ = std::max(zr, 0.2f);
    const float H = yhi - ylo;

    // Four wheels: fit a circle to the lowest band at each corner. A tyre sits
    // on the ground, so the fitted centre must be one radius above the lowest
    // point. Wheels that do not pass the checks stay part of the static body.
    float wc[4][3];
    float wr[4];
    bool wok[4] = {false, false, false, false};
    int wn = 0;
    std::vector<uint32_t> sel;
    for (int q = 0; q < 4 && wn < 4 && !def.isBuilding; q++) {
      const float sx = (q & 1) ? 1.0f : -1.0f;
      const float sz = (q & 2) ? 1.0f : -1.0f;
      double cxs = 0, czs = 0;
      int cn = 0;
      for (uint32_t i = 0; i < verts; i++) {
        if (vf[i * 8 + 1] > ylo + 0.05f * H) continue;
        if (vf[i * 8] * sx <= 0.0f || vf[i * 8 + 2] * sz <= 0.0f) continue;
        cxs += vf[i * 8];
        czs += vf[i * 8 + 2];
        cn++;
      }
      if (cn < 8) continue;
      const float cx = static_cast<float>(cxs / cn);
      const float czGuess = static_cast<float>(czs / cn);
      sel.clear();
      for (uint32_t i = 0; i < verts; i++) {
        if (std::fabs(vf[i * 8] - cx) > 0.13f) continue;
        if (vf[i * 8 + 1] > ylo + 0.03f) continue;
        if (std::fabs(vf[i * 8 + 2] - czGuess) > 0.32f) continue;
        sel.push_back(i);
      }
      float cz = 0, cy = 0, r = 0;
      if (!fitCircle(vf, sel, &cz, &cy, &r)) continue;
      if (!(r > 0.02f && r < 0.5f * H)) continue;
      if (std::fabs((cy - r) - ylo) > 0.20f * r + 0.01f) continue;
      wc[wn][0] = cx;
      wc[wn][1] = cy;
      wc[wn][2] = cz;
      wr[wn] = r;
      wn++;
    }

    // Keep only wheels that carry real tyre geometry.
    std::vector<float> wheelId(verts, -1.0f);
    int kept = 0;
    float rsum = 0.0f;
    for (int k = 0; k < wn; k++) {
      int members = 0;
      for (uint32_t i = 0; i < verts; i++) {
        if (std::fabs(vf[i * 8] - wc[k][0]) > 0.14f) continue;
        const float dy = vf[i * 8 + 1] - wc[k][1];
        const float dz = vf[i * 8 + 2] - wc[k][2];
        if (dy * dy + dz * dz > wr[k] * wr[k] * 1.15f) continue;
        members++;
      }
      wok[k] = members >= 60;
      if (wok[k]) {
        rsum += wr[k];
        kept++;
      }
    }
    if (!def.isBuilding && kept >= 3) {
      m.wheelR = rsum / kept;
      for (int k = 0; k < wn; k++) {
        if (!wok[k]) continue;
        const int slot = m.wheelCount;
        if (slot >= 4) break;
        for (int c = 0; c < 3; c++) m.wheelC[slot][c] = wc[k][c];
        m.wheelCount++;
        for (uint32_t i = 0; i < verts; i++) {
          if (wheelId[i] >= 0.0f) continue;
          if (std::fabs(vf[i * 8] - wc[k][0]) > 0.14f) continue;
          const float dy = vf[i * 8 + 1] - wc[k][1];
          const float dz = vf[i * 8 + 2] - wc[k][2];
          if (dy * dy + dz * dz > wr[k] * wr[k] * 1.15f) continue;
          wheelId[i] = static_cast<float>(slot);
        }
      }
    } else {
      m.wheelCount = 0;
      m.wheelR = 0.0f;
    }

    // Triangles fully inside one wheel spin; everything else stays on the body.
    std::vector<uint32_t> baseIdx, wheelIdx;
    baseIdx.reserve(idxs);
    for (uint32_t t = 0; t + 2 < idxs; t += 3) {
      const float a = wheelId[vi[t]], b = wheelId[vi[t + 1]], c = wheelId[vi[t + 2]];
      if (m.wheelCount > 0 && a >= 0.0f && a == b && a == c) {
        wheelIdx.push_back(vi[t]);
        wheelIdx.push_back(vi[t + 1]);
        wheelIdx.push_back(vi[t + 2]);
      } else {
        baseIdx.push_back(vi[t]);
        baseIdx.push_back(vi[t + 1]);
        baseIdx.push_back(vi[t + 2]);
      }
    }
    if (wheelIdx.size() < 300) {
      m.wheelCount = 0;
      baseIdx.assign(vi, vi + idxs);
      wheelIdx.clear();
      wheelId.assign(verts, -1.0f);
    }

    glGenBuffers(1, &m.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts) * 32, bytes.data() + 16,
                 GL_STATIC_DRAW);
    m.indexCount = static_cast<int>(baseIdx.size());
    glGenBuffers(1, &m.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(baseIdx.size() * sizeof(uint32_t)), baseIdx.data(),
                 GL_STATIC_DRAW);
    if (!wheelIdx.empty()) {
      m.wheelIndexCount = static_cast<int>(wheelIdx.size());
      glGenBuffers(1, &m.wibo);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.wibo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                   static_cast<GLsizeiptr>(wheelIdx.size() * sizeof(uint32_t)),
                   wheelIdx.data(), GL_STATIC_DRAW);
      glGenBuffers(1, &m.wvbo);
      glBindBuffer(GL_ARRAY_BUFFER, m.wvbo);
      glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts * sizeof(float)),
                   wheelId.data(), GL_STATIC_DRAW);
    }
    if (!loadTex(base + "_alb.pptex", &m.alb) || !loadTex(base + "_orm.pptex", &m.orm) ||
        !loadTex(base + "_nrm.pptex", &m.nrm)) {
      if (m.vbo) glDeleteBuffers(1, &m.vbo);
      if (m.ibo) glDeleteBuffers(1, &m.ibo);
      if (m.wibo) glDeleteBuffers(1, &m.wibo);
      if (m.wvbo) glDeleteBuffers(1, &m.wvbo);
      if (m.alb) glDeleteTextures(1, &m.alb);
      if (m.orm) glDeleteTextures(1, &m.orm);
      if (m.nrm) glDeleteTextures(1, &m.nrm);
      continue;
    }
    std::printf("imported %s: %d tris, %d wheels, r=%.3f\n", def.name.c_str(),
                (m.indexCount + m.wheelIndexCount) / 3, m.wheelCount, m.wheelR);
    imported_.push_back(m);
    if (!m.isBuilding) carModels_.push_back(static_cast<int>(imported_.size()) - 1);
  }
  if (!imported_.empty()) {
    std::printf("imported cars: %zu meshes, %zu streamed buildings, %zu trees and props\n",
                imported_.size(), imported_.size() - carModels_.size() - furnitureModels_.size(),
                furnitureModels_.size());
  }
  return !imported_.empty();
}

// ---------------------------------------------------------- streaming -----
// Upload one cooked building, tree or prop. The mesh is already centred on
// its footprint by the build step, so no vertex analysis is needed here.
bool Renderer::ensureModel(int index) {
  if (index < 0 || index >= static_cast<int>(imported_.size())) return false;
  ImportedModel& m = imported_[index];
  if (m.resident) {
    m.lastUse = static_cast<int>(frame_);
    return true;
  }
  if (!loader_) return false;
  const std::string base = std::string("models/") + m.name;
  std::vector<uint8_t> bytes;
  if (!loader_((base + ".ppmesh").c_str(), bytes)) return false;
  if (bytes.size() < 16 || std::memcmp(bytes.data(), "PPME0001", 8) != 0) return false;
  uint32_t verts = 0, idxs = 0;
  std::memcpy(&verts, bytes.data() + 8, 4);
  std::memcpy(&idxs, bytes.data() + 12, 4);
  const size_t need = 16 + static_cast<size_t>(verts) * 32 + static_cast<size_t>(idxs) * 4;
  if (verts == 0 || idxs == 0 || bytes.size() < need) return false;
  const uint32_t* vi = reinterpret_cast<const uint32_t*>(
      bytes.data() + 16 + static_cast<size_t>(verts) * 32);
  for (uint32_t i = 0; i < idxs; i++) {
    if (vi[i] >= verts) return false;
  }

  glGenBuffers(1, &m.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts) * 32, bytes.data() + 16,
               GL_STATIC_DRAW);
  m.indexCount = static_cast<int>(idxs);
  glGenBuffers(1, &m.ibo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(idxs * sizeof(uint32_t)), vi, GL_STATIC_DRAW);

  auto loadTex = [&](const std::string& path, unsigned int* out) {
    std::vector<uint8_t> b;
    if (!loader_(path.c_str(), b)) return false;
    return loadTexture(b, out);
  };
  if (!loadTex(base + "_alb.pptex", &m.alb) || !loadTex(base + "_orm.pptex", &m.orm) ||
      !loadTex(base + "_nrm.pptex", &m.nrm)) {
    releaseModel(index);
    return false;
  }
  m.resident = true;
  m.lastUse = static_cast<int>(frame_);
  return true;
}

void Renderer::releaseModel(int index) {
  if (index < 0 || index >= static_cast<int>(imported_.size())) return;
  ImportedModel& m = imported_[index];
  if (m.vbo) glDeleteBuffers(1, &m.vbo);
  if (m.ibo) glDeleteBuffers(1, &m.ibo);
  if (m.alb) glDeleteTextures(1, &m.alb);
  if (m.orm) glDeleteTextures(1, &m.orm);
  if (m.nrm) glDeleteTextures(1, &m.nrm);
  m.vbo = m.ibo = m.alb = m.orm = m.nrm = 0;
  m.indexCount = 0;
  m.resident = false;
}

// Keeps the GPU filled with the models the camera can see right now (at most
// 80 of them) and frees the rest. 600 CC0 models never sit in memory at once.
void Renderer::updateModelResidency() {
  if (imported_.empty() || furnitureModels_.empty()) return;
  wanted_.assign(imported_.size(), 0);
  for (const ImportedInst& in : importedInst_) {
    if (in.model >= 0 && in.model < static_cast<int>(wanted_.size())) wanted_[in.model] = 1;
  }
  for (const CityDraw& d : cityDraws_) {
    if (d.model >= 0 && d.model < static_cast<int>(wanted_.size())) wanted_[d.model] = 1;
  }

  const size_t kMaxResident = 80;
  int loaded = 0;
  // Real places load before anything else: the 80-model budget must never
  // leave a wat, a palace or a mall as an empty plot because street props
  // and parked cars took the last slots. If the budget is full, one ordinary
  // city mesh gives its slot back.
  std::vector<uint8_t> placeModel(imported_.size(), 0);
  for (const ImportedInst& in : landmarkInst_) {
    if (in.model >= 0 && in.model < static_cast<int>(placeModel.size()))
      placeModel[in.model] = 1;
  }
  for (const ImportedInst& in : landmarkInst_) {
    if (loaded >= 6) break;
    const int idx = in.model;
    if (idx < 0 || idx >= static_cast<int>(imported_.size())) continue;
    if (!wanted_[idx] || imported_[idx].resident) continue;
    if (resident_.size() >= kMaxResident) {
      bool freed = false;
      for (size_t r = 0; r < resident_.size(); r++) {
        const int mi = resident_[r];
        if (mi < 0 || mi >= static_cast<int>(placeModel.size())) continue;
        if (placeModel[mi]) continue;
        releaseModel(mi);
        resident_.erase(resident_.begin() + static_cast<long>(r));
        freed = true;
        break;
      }
      if (!freed) break;
    }
    if (ensureModel(idx)) {
      resident_.push_back(idx);
      loaded++;
    }
    wanted_[idx] = 2;
  }
  for (const ImportedInst& in : importedInst_) {
    if (loaded >= 6) break;
    const int idx = in.model;
    if (idx < 0 || idx >= static_cast<int>(imported_.size())) continue;
    if (!wanted_[idx] || imported_[idx].resident) continue;
    if (resident_.size() >= kMaxResident) break;
    if (ensureModel(idx)) {
      resident_.push_back(idx);
      loaded++;
    }
    wanted_[idx] = 2;   // tried this frame
  }
  for (const CityDraw& d : cityDraws_) {
    if (loaded >= 8) break;
    const int idx = d.model;
    if (idx < 0 || idx >= static_cast<int>(imported_.size())) continue;
    if (wanted_[idx] != 1 || imported_[idx].resident) continue;
    if (resident_.size() >= kMaxResident) break;
    if (ensureModel(idx)) {
      resident_.push_back(idx);
      loaded++;
    }
    wanted_[idx] = 2;
  }

  // Drop the models no draw asked for in the last four seconds.
  const int now = static_cast<int>(frame_);
  size_t keep = 0;
  for (size_t i = 0; i < resident_.size(); i++) {
    const int idx = resident_[i];
    if (idx < 0 || idx >= static_cast<int>(imported_.size())) continue;
    if (wanted_[idx]) {
      imported_[idx].lastUse = now;
      resident_[keep++] = idx;
      continue;
    }
    if (resident_.size() > 48 && now - imported_[idx].lastUse > 240) {
      releaseModel(idx);
      continue;
    }
    resident_[keep++] = idx;
  }
  resident_.resize(keep);
}

void Renderer::buildImportedInstances(const Game& game) {
  importedInst_.clear();
  playerImported_ = false;
  trafficImported_.assign(game.traffic.size(), 0);
  if (imported_.empty()) return;

  auto find = [&](const char* n) {
    for (size_t i = 0; i < imported_.size(); ++i) {
      if (imported_[i].name == n) return static_cast<int>(i);
    }
    return -1;
  };
  auto kindName = [](int model) -> const char* {
    switch (static_cast<VehicleKind>(vehicleSpec(model).kind)) {
      case VK_SEDAN: return "sedan";
      case VK_SUV: return "suv";
      case VK_VAN:
      case VK_MINIBUS: return "van";
      case VK_TUKTUK: return "tuktuk";
      case VK_SPORT: return "sport";
      default: return nullptr;
    }
  };

  // The player's car.
  {
    const char* nm = kindName(game.model);
    int m = find(nm ? nm : "sedan");
    if (m < 0) m = 0;
    const float scale = imported_[m].length / imported_[m].meshLength;
    importedInst_.push_back({m, game.carX, -imported_[m].meshMinY * scale, game.carZ,
                             game.carHeading, scale});
    playerImported_ = true;
  }
  // Nearby traffic: a real car or motorbike mesh picked from the pool, so the
  // street holds many different vehicles instead of five repeated kinds.
  int count = 0;
  for (size_t i = 0; i < game.traffic.size() && count < 26; ++i) {
    const TrafficCar& c = game.traffic[i];
    const float dx = c.x - game.camX, dz = c.z - game.camZ;
    if (dx * dx + dz * dz > 150.0f * 150.0f) continue;
    int m = -1;
    if (!carModels_.empty()) {
      uint32_t h = static_cast<uint32_t>(i + 1) * 2654435761u;
      h ^= h >> 13;
      h *= 2246822519u;
      h ^= h >> 15;
      m = carModels_[h % carModels_.size()];
    } else {
      const char* nm = kindName(c.model);
      if (!nm) continue;
      m = find(nm);
      if (m < 0) continue;
    }
    const float scale = imported_[m].length / imported_[m].meshLength;
    importedInst_.push_back(
        {m, c.x, -imported_[m].meshMinY * scale, c.z, c.heading, scale});
    trafficImported_[i] = 1;
    count++;
  }

  // Parked vehicles near the camera: motorbikes and cars along the kerb.
  if (!parkedCells_.empty()) {
    const float cell = 200.0f;
    const int cx = static_cast<int>(std::floor(game.camX / cell));
    const int cz = static_cast<int>(std::floor(game.camZ / cell));
    int parked = 0;
    const float reach2 = 170.0f * 170.0f;
    for (int dz = -1; dz <= 1 && parked < 90; dz++) {
      for (int dx = -1; dx <= 1 && parked < 90; dx++) {
        const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx + dx)) << 32) |
                             static_cast<uint32_t>(cz + dz);
        auto it = parkedCells_.find(key);
        if (it == parkedCells_.end()) continue;
        for (int idx : it->second) {
          if (parked >= 90) break;
          const ImportedInst& p = parkedInst_[idx];
          const float ox = p.x - game.camX, oz = p.z - game.camZ;
          if (ox * ox + oz * oz > reach2) continue;
          importedInst_.push_back(p);
          parked++;
        }
      }
    }
  }

  // Street trees, palms, props and boats around the camera.
  if (!propCells_.empty()) {
    const float cell = 120.0f;
    const int cx = static_cast<int>(std::floor(game.camX / cell));
    const int cz = static_cast<int>(std::floor(game.camZ / cell));
    const float reach2 = 150.0f * 150.0f;
    int n = 0;
    for (int dz = -1; dz <= 1 && n < 110; dz++) {
      for (int dx = -1; dx <= 1 && n < 110; dx++) {
        const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx + dx)) << 32) |
                             static_cast<uint32_t>(cz + dz);
        auto it = propCells_.find(key);
        if (it == propCells_.end()) continue;
        for (int idx : it->second) {
          if (n >= 110) break;
          const ImportedInst& p = propInst_[idx];
          const float ox = p.x - game.camX, oz = p.z - game.camZ;
          if (ox * ox + oz * oz > reach2) continue;
          importedInst_.push_back(p);
          n++;
        }
      }
    }
  }

  // Landmarks: real coordinates, drawn with the CC0 mesh that fits best.
  for (const ImportedInst& lm : landmarkInst_) {
    const float ox = lm.x - game.camX, oz = lm.z - game.camZ;
    if (ox * ox + oz * oz > 520.0f * 520.0f) continue;
    importedInst_.push_back(lm);
  }

  // CC0 GLB buildings are drawn by the instanced pass (see drawCity).
  buildCityDraws(game);
  updateModelResidency();
}

void Renderer::planCityModels(const MapData& map) {
  cityPlans_.clear();
  replacedBuilding_.assign(map.buildings.size(), 0);
  if (imported_.empty() || map.buildings.empty()) return;

  // Model slots per kind, so a temple never gets a warehouse mesh.
  std::vector<int> byKind[CK_COUNT];
  for (size_t i = 0; i < imported_.size(); i++) {
    const ImportedModel& m = imported_[i];
    if (m.isBuilding && m.kind >= 0 && m.kind < CK_COUNT) byKind[m.kind].push_back(static_cast<int>(i));
  }
  size_t usable = 0;
  for (int k = 0; k < CK_COUNT; k++) usable += byKind[k].size();
  if (usable == 0) return;

  for (size_t i = 0; i < map.buildings.size(); i++) {
    const Building& b = map.buildings[i];
    if (b.ptCount < 3) continue;
    // One building in eight: a real mesh, the rest stay procedural. Enough
    // variety to read as a real city, light enough for a phone GPU.
    uint32_t hh = static_cast<uint32_t>(i) * 2654435761u;
    hh ^= hh >> 13;
    hh *= 2246822519u;
    hh ^= hh >> 15;
    if (hh % 3u != 0u) continue;

    const CityKind ck = cityKindForBuilding(b.kind, b.height);
    if (ck == CK_NONE || byKind[ck].empty()) continue;
    const int mi = byKind[ck][(hh >> 8) % byKind[ck].size()];
    const ImportedModel& m = imported_[mi];

    float xlo = 1e9f, xhi = -1e9f, zlo = 1e9f, zhi = -1e9f;
    double cxs = 0, czs = 0;
    float bestLen = 0.0f, bx = 0.0f, bz = 1.0f;
    for (uint32_t k = 0; k < b.ptCount; k++) {
      const RoadPt& p = map.buildPts[b.firstPt + k];
      const RoadPt& q = map.buildPts[b.firstPt + (k + 1) % b.ptCount];
      xlo = std::min(xlo, p.x);
      xhi = std::max(xhi, p.x);
      zlo = std::min(zlo, p.z);
      zhi = std::max(zhi, p.z);
      cxs += p.x;
      czs += p.z;
      const float len = std::hypot(q.x - p.x, q.z - p.z);
      if (len > bestLen) {
        bestLen = len;
        bx = q.x - p.x;
        bz = q.z - p.z;
      }
    }
    const float w = xhi - xlo, d = zhi - zlo;
    if (w < 4.0f || d < 4.0f) continue;

    const float targetH = clampf(b.height, 5.0f, 132.0f);
    const float hScale = targetH / m.meshHeight;
    // Never let the model grow past the footprint, or it covers the street.
    const float fScale = std::max(w, d) / std::max(m.meshSpanX, m.meshSpanZ);
    CityPlan plan;
    plan.model = mi;
    plan.building = static_cast<int>(i);
    plan.x = static_cast<float>(cxs / b.ptCount);
    plan.z = static_cast<float>(czs / b.ptCount);
    plan.heading = std::atan2(bx, bz);
    plan.scale = std::min(hScale, fScale * 1.05f);
    // Small size and angle changes per building, so a street never shows the
    // same mesh at the same scale twice.
    const uint32_t vh = hh * 747796405u + 2891336453u;
    plan.scale *= 0.92f + ((vh >> 7) & 0xFFu) / 255.0f * 0.16f;
    plan.heading += (((vh >> 15) & 0xFFu) / 255.0f - 0.5f) * 0.10f;
    cityPlans_.push_back(plan);
    replacedBuilding_[i] = 1;
  }
  std::printf("city models: %zu of %zu buildings draw a downloaded CC0 mesh\n",
              cityPlans_.size(), map.buildings.size());
}

// Places the landmarks once, using the same local metres as the map import
// (tools/import_map.py): +X east, +Z south, origin at Independence Monument.
void Renderer::planLandmarks(const MapData& map) {
  landmarkInst_.clear();
  if (imported_.empty()) return;
  const double mPerLon = 111320.0 * std::cos(map.lat0 * 3.14159265358979 / 180.0);
  auto findModel = [this](const char* want, bool wantBuilding) {
    for (size_t i = 0; i < imported_.size(); i++) {
      const ImportedModel& m = imported_[i];
      if (m.isBuilding != wantBuilding) continue;
      if (m.name.find(want) != std::string::npos) return static_cast<int>(i);
    }
    return -1;
  };
  int placed = 0;
  for (const LandmarkDef& d : kLandmarks) {
    const int pick = findModel(d.model, true);
    if (pick < 0) {
      std::printf("landmark missing model: %s (%s)\n", d.label, d.model);
      continue;
    }
    const float x = static_cast<float>((d.lon - map.lon0) * mPerLon);
    const float z = static_cast<float>((map.lat0 - d.lat) * 110574.0);
    if (x < map.minX - 80.0f || x > map.maxX + 80.0f || z < map.minZ - 80.0f ||
        z > map.maxZ + 80.0f) {
      std::printf("landmark outside map: %s\n", d.label);
      continue;
    }
    const ImportedModel& m = imported_[pick];
    ImportedInst in;
    in.model = pick;
    in.x = x;
    in.z = z;
    in.y = 0.0f;
    in.heading = d.heading;
    in.scale = d.height / std::max(m.meshHeight, 0.2f);
    in.shadow = true;
    landmarkInst_.push_back(in);
    placed++;

    // Site ring: the same CC0 props a real yard has (palms at a wat, flag
    // poles at the palace, parked cars in a mall forecourt, sign boards at a
    // market). This is the mix of GLB models and C++ placement.
    if (d.detail && d.detailCount > 0) {
      const int dp = findModel(d.detail, false);
      if (dp < 0) {
        std::printf("landmark detail missing: %s (%s)\n", d.label, d.detail);
      } else {
        const ImportedModel& dm = imported_[dp];
        const bool car = std::strncmp(d.detail, "veh_", 4) == 0;
        for (int k = 0; k < d.detailCount; k++) {
          const float ang = d.heading +
                            6.2831853f * static_cast<float>(k) /
                                static_cast<float>(d.detailCount);
          ImportedInst p;
          p.model = dp;
          p.x = x + std::cos(ang) * d.detailRadius;
          p.z = z + std::sin(ang) * d.detailRadius;
          if (car) {
            p.scale = dm.length > 0.5f
                          ? dm.length / std::max(dm.meshLength, 0.2f)
                          : d.detailH / std::max(dm.meshHeight, 0.2f);
            p.heading = ang + 1.5707963f;   // nose along the ring
          } else {
            p.scale = d.detailH / std::max(dm.meshHeight, 0.2f);
            p.heading = ang;
          }
          p.y = -dm.meshMinY * p.scale;
          p.shadow = true;
          landmarkInst_.push_back(p);
        }
      }
    }

    // Take the procedural boxes off the landmark plot, so the real model is
    // not hidden behind an OSM building block.
    const float clearR = d.clear;
    for (size_t bi = 0; bi < map.buildings.size(); bi++) {
      const Building& b = map.buildings[bi];
      if (b.ptCount < 3) continue;
      double cxs = 0, czs = 0;
      for (uint32_t k = 0; k < b.ptCount; k++) {
        cxs += map.buildPts[b.firstPt + k].x;
        czs += map.buildPts[b.firstPt + k].z;
      }
      const float bxx = static_cast<float>(cxs / b.ptCount);
      const float bzz = static_cast<float>(czs / b.ptCount);
      if ((bxx - x) * (bxx - x) + (bzz - z) * (bzz - z) <= clearR * clearR)
        replacedBuilding_[bi] = 1;
    }
  }
  std::printf("landmarks placed: %d of %d, %zu model instances\n", placed,
              kLandmarkCount, landmarkInst_.size());
}

// Parked cars and motorbikes along the kerb of every drivable street. The
// layout is planned once from the real road network; the camera draws only the
// ones close to it (see buildImportedInstances).
void Renderer::planParkedVehicles(const MapData& map) {
  parkedInst_.clear();
  if (carModels_.empty() || map.roads.empty() || map.roadPts.empty()) return;

  std::vector<int> bikes, cars;
  for (int idx : carModels_) {
    if (idx < 0 || idx >= static_cast<int>(imported_.size())) continue;
    const std::string& n = imported_[idx].name;
    if (n.find("scooter") != std::string::npos || n.find("motorcycle") != std::string::npos)
      bikes.push_back(idx);
    else
      cars.push_back(idx);
  }
  if (bikes.empty() && cars.empty()) return;

  uint32_t seed = 0x51ED2701u;
  auto rnd = [&seed]() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed & 0xFFFFFFu) / 16777216.0f;
  };

  const float kStep = 26.0f;    // metres between two possible parking spots
  const float kCell = 200.0f;   // spatial bucket, matches buildImportedInstances
  const size_t kMaxSpots = 120000;

  for (size_t ri = 0; ri < map.roads.size() && parkedInst_.size() < kMaxSpots; ri++) {
    const Road& rd = map.roads[ri];
    if (rd.cls > ROAD_SERVICE) continue;             // no parking on footways
    const float half = map.roadWidth(rd.cls) * 0.5f + 1.25f;
    float carry = 0.0f;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      const float ex = b.x - a.x, ez = b.z - a.z;
      const float len = std::hypot(ex, ez);
      if (len < 2.0f) continue;
      const float ux = ex / len, uz = ez / len;
      const float heading = std::atan2(ex, ez);
      float s = carry;
      for (; s < len; s += kStep) {
        if (rnd() > 0.55f) continue;                 // only some spots are taken
        const float side = rnd() < 0.5f ? 1.0f : -1.0f;
        const int pick = (rnd() < 0.55f && !bikes.empty())
                             ? bikes[(seed >> 8) % bikes.size()]
                             : (cars.empty() ? bikes[0] : cars[(seed >> 8) % cars.size()]);
        const ImportedModel& mm = imported_[pick];
        const float scale = mm.length / mm.meshLength;
        ImportedInst in;
        in.model = pick;
        in.x = a.x + ux * s - uz * half * side;
        in.z = a.z + uz * s + ux * half * side;
        in.y = -mm.meshMinY * scale;
        in.heading = heading;
        in.scale = scale;
        in.shadow = true;
        const int idx = static_cast<int>(parkedInst_.size());
        parkedInst_.push_back(in);
        const uint64_t key =
            (static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int>(std::floor(in.x / kCell)))) << 32) |
            static_cast<uint32_t>(static_cast<int>(std::floor(in.z / kCell)));
        parkedCells_[key].push_back(idx);
        if (parkedInst_.size() >= kMaxSpots) break;
      }
      carry = (carry - s) > 0.0f ? (carry - s) : 0.0f;   // keep the spacing across segments
      carry += kStep;
      if (carry > len) carry -= len;
    }
  }
  std::printf("parked vehicles: %zu spots (%zu bikes, %zu cars in the pool)\n",
              parkedInst_.size(), bikes.size(), cars.size());
}

// Trees, palms, street props and boats. They use the same instanced model
// path as the cars, so a downloaded GLB needs no extra shader.
void Renderer::planStreetFurniture(const MapData& map) {
  propInst_.clear();
  propCells_.clear();
  if (furnitureModels_.empty() || map.roads.empty()) return;

  std::vector<int> trees, palms, props, boats;
  for (int idx : furnitureModels_) {
    if (idx < 0 || idx >= static_cast<int>(imported_.size())) continue;
    const int k = imported_[idx].kind;
    if (k == -2) trees.push_back(idx);
    else if (k == -3) palms.push_back(idx);
    else if (k == -4) {
      props.push_back(idx);
      // Only a hull belongs on the river: a street lamp must not float.
      const std::string& n = imported_[idx].name;
      if (n.find("boat") != std::string::npos || n.find("canoe") != std::string::npos ||
          n.find("ferry") != std::string::npos || n.find("sampan") != std::string::npos ||
          n.find("dinghy") != std::string::npos)
        boats.push_back(idx);
    }
  }
  if (trees.empty() && palms.empty() && props.empty()) return;

  uint32_t seed = 0x2F6E2B1u;
  auto rnd = [&seed]() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed & 0xFFFFFFu) / 16777216.0f;
  };
  const float kCell = 120.0f;
  // Budget of placement points, spread evenly over the WHOLE road network.
  // The network is ~7,690 km; a fixed 40,000 cap only covered the first ~11%
  // of roads, so most of the city had no trees. A step derived from the total
  // length puts a tree or prop on every road, in every district.
  const size_t kMax = 200000;
  float totalLen = 0.0f;
  for (const Road& rd : map.roads) {
    if (rd.cls > ROAD_FOOT) continue;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      const float l = std::hypot(b.x - a.x, b.z - a.z);
      if (l >= 4.0f) totalLen += l;
    }
  }
  const float step = std::max(6.0f, totalLen / static_cast<float>(kMax));
  auto push = [&](const ImportedInst& in) {
    const int idx = static_cast<int>(propInst_.size());
    propInst_.push_back(in);
    const uint64_t key =
        (static_cast<uint64_t>(static_cast<uint32_t>(
             static_cast<int>(std::floor(in.x / kCell)))) << 32) |
        static_cast<uint32_t>(static_cast<int>(std::floor(in.z / kCell)));
    propCells_[key].push_back(idx);
  };

  for (const Road& rd : map.roads) {
    if (propInst_.size() >= kMax) break;
    if (rd.cls > ROAD_FOOT) continue;
    const float half = map.roadWidth(rd.cls) * 0.5f;
    float carry = 0.0f;
    for (uint32_t k = 0; k + 1 < rd.ptCount && propInst_.size() < kMax; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      const float ex = b.x - a.x, ez = b.z - a.z;
      const float len = std::hypot(ex, ez);
      if (len < 4.0f) continue;
      const float ux = ex / len, uz = ez / len;
      float s = carry;
      for (; s < len && propInst_.size() < kMax; s += step) {
        const float r = rnd();
        int pool = -1;
        if (r < 0.30f) pool = trees.empty() ? -1 : 0;
        else if (r < 0.40f) pool = palms.empty() ? -1 : 1;
        else if (r < 0.52f) pool = props.empty() ? -1 : 2;
        if (pool < 0) continue;
        const std::vector<int>& src = pool == 0 ? trees : (pool == 1 ? palms : props);
        const int pick = src[(seed >> 9) % src.size()];
        const ImportedModel& mm = imported_[pick];
        const float side = rnd() < 0.5f ? 1.0f : -1.0f;
        const float off = half + (pool == 2 ? 2.0f : 3.2f);
        ImportedInst in;
        in.model = pick;
        in.x = a.x + ux * s - uz * off * side;
        in.z = a.z + uz * s + ux * off * side;
        // Palms and trees keep a real street height; small props stay near 1 m.
        // A model with a real height on the manifest (a 6 m street lamp, a
        // 0.9 m hydrant) keeps that height instead.
        float target = pool == 1 ? (8.0f + rnd() * 4.0f)
                       : pool == 0 ? (5.0f + rnd() * 3.5f)
                                   : (0.9f + rnd() * 0.7f);
        if (mm.targetH > 0.0f) target = mm.targetH * (0.94f + rnd() * 0.12f);
        in.scale = target / std::max(mm.meshHeight, 0.2f);
        in.heading = pool == 2 ? std::atan2(ux, uz) : rnd() * 6.2831f;
        in.y = 0.0f;
        in.shadow = true;
        push(in);
      }
      carry = s - len;
      if (carry < 0.0f) carry = 0.0f;
    }
  }

  // Boats on the river and the lake: hulls inside the large water polygons.
  if (!boats.empty()) {
    for (const WaterPoly& w : map.waters) {
      if (w.ptCount < 4 || propInst_.size() >= kMax) continue;
      float xlo = 1e9f, xhi = -1e9f, zlo = 1e9f, zhi = -1e9f;
      for (uint32_t k = 0; k < w.ptCount; k++) {
        const RoadPt& p = map.waterPts[w.firstPt + k];
        xlo = std::min(xlo, p.x);
        xhi = std::max(xhi, p.x);
        zlo = std::min(zlo, p.z);
        zhi = std::max(zhi, p.z);
      }
      if (xhi - xlo < 60.0f || zhi - zlo < 60.0f) continue;
      int placed = 0;
      for (int t = 0; t < 24 && placed < 3; t++) {
        const float x = xlo + rnd() * (xhi - xlo);
        const float z = zlo + rnd() * (zhi - zlo);
        if (!pointInPolygon(map.waterPts, w.firstPt, w.ptCount, x, z)) continue;
        const int pick = boats[(seed >> 9) % boats.size()];
        const ImportedModel& mm = imported_[pick];
        ImportedInst in;
        in.model = pick;
        in.x = x;
        in.z = z;
        in.y = 0.12f;
        in.scale = 5.0f / std::max(mm.meshSpanX, mm.meshSpanZ);
        in.heading = rnd() * 6.2831f;
        in.shadow = false;
        push(in);
        placed++;
      }
    }
  }
  std::printf("street furniture: %zu spots (%zu tree, %zu palm, %zu prop models)\n",
              propInst_.size(), trees.size(), palms.size(), props.size());
}

void Renderer::drawImported(const M4& vp, const V3& eye, const V3& sunN,
                            const V3& fogColor, float day, float night, float sunI) {
  if (importedInst_.empty() || imported_.empty() || !carProg_) return;
  glUseProgram(carProg_);
  glUniformMatrix4fv(uCarVp_, 1, GL_FALSE, vp.m);
  glUniform3f(uCarCam_, eye.x, eye.y, eye.z);
  glUniform3f(uCarSun_, sunN.x, sunN.y, sunN.z);
  glUniform1f(uCarSunI_, sunI);
  glUniform3f(uCarFogColor_, fogColor.x, fogColor.y, fogColor.z);
  glUniform1f(uCarFog_, kFogDensity);
  const V3 dayColor = {0.10f + 0.90f * day, 0.12f + 0.88f * day, 0.22f + 0.78f * day};
  glUniform3f(uCarDay_, dayColor.x, dayColor.y, dayColor.z);
  glUniform1f(uCarNight_, night);
  glUniform1i(uCarAlb_, 0);
  glUniform1i(uCarOrm_, 1);
  glUniform1i(uCarNrm_, 2);

  for (const ImportedInst& in : importedInst_) {
    const ImportedModel& m = imported_[in.model];
    if (!m.resident) continue;   // still streaming in
    const M4 model = matMul(matMul(matTranslate(v3(in.x, in.y, in.z)),
                                    matRotY(in.heading)),
                            matScale(v3(in.scale, in.scale, in.scale)));
    glUniformMatrix4fv(uCarModel_, 1, GL_FALSE, model.m);
    glUniform3fv(uCarWheelC_, 4, m.wheelC[0]);
    glUniform1f(uCarWheelR_, m.wheelR);
    // Wheel angle from the distance driven along the heading: no per-car state
    // and it stays smooth as the car moves.
    float ang = 0.0f;
    if (m.wheelCount > 0 && m.wheelR > 0.001f) {
      const float dist = in.x * std::sin(in.heading) + in.z * std::cos(in.heading);
      ang = dist / (m.wheelR * in.scale);
    }
    glUniform1f(uCarWheelA_, ang);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m.alb);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m.orm);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m.nrm);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(24));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glDisableVertexAttribArray(5);
    glVertexAttrib1f(5, -1.0f);   // -1 = body geometry, no wheel rotation
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glDrawElements(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr);
    if (m.wheelIndexCount > 0 && m.wvbo) {
      glBindBuffer(GL_ARRAY_BUFFER, m.wvbo);
      glEnableVertexAttribArray(5);
      glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 0, nullptr);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.wibo);
      glDrawElements(GL_TRIANGLES, m.wheelIndexCount, GL_UNSIGNED_INT, nullptr);
      glDisableVertexAttribArray(5);
    }
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(4);
  }
  glActiveTexture(GL_TEXTURE0);
}

// Imported cars into the sun shadow map, so they cast a real shadow.
void Renderer::drawImportedShadow(const M4& lightVp) {
  if (importedInst_.empty() || imported_.empty() || !shadowProg_) return;
  glUseProgram(shadowProg_);
  for (const ImportedInst& in : importedInst_) {
    const ImportedModel& m = imported_[in.model];
    if (!m.resident) continue;
    if (m.isBuilding && !in.shadow) continue;
    const M4 model = matMul(matMul(matTranslate(v3(in.x, in.y, in.z)),
                                    matRotY(in.heading)),
                            matScale(v3(in.scale, in.scale, in.scale)));
    const M4 mvp = matMul(lightVp, model);
    glUniformMatrix4fv(uShadowMvp_, 1, GL_FALSE, mvp.m);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glDrawElements(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr);
    if (m.wheelIndexCount > 0) {
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.wibo);
      glDrawElements(GL_TRIANGLES, m.wheelIndexCount, GL_UNSIGNED_INT, nullptr);
    }
    glDisableVertexAttribArray(0);
  }
}

// Picks the buildings that draw a downloaded CC0 mesh this frame, nearest
// first, and builds one instance matrix block per model.
void Renderer::buildCityDraws(const Game& game) {
  cityDraws_.clear();
  cityInstData_.clear();
  if (cityPlans_.empty() || imported_.empty()) return;

  cityCand_.clear();
  const float reach = 260.0f;
  for (size_t i = 0; i < cityPlans_.size(); i++) {
    const CityPlan& p = cityPlans_[i];
    const float dx = p.x - game.camX, dz = p.z - game.camZ;
    const float d2 = dx * dx + dz * dz;
    if (d2 > reach * reach) continue;
    cityCand_.push_back({d2, static_cast<int>(i)});
  }
  if (cityCand_.empty()) return;
  std::sort(cityCand_.begin(), cityCand_.end(),
            [](const CityCand& a, const CityCand& b) { return a.d2 < b.d2; });
  const size_t kMaxCityInstances = 180;
  const size_t n = std::min(cityCand_.size(), kMaxCityInstances);

  std::vector<int> countPer(imported_.size(), 0);
  for (size_t k = 0; k < n; k++) countPer[cityPlans_[cityCand_[k].idx].model]++;
  std::vector<int> writeAt(imported_.size(), -1);
  int cursor = 0;
  for (size_t m = 0; m < imported_.size(); m++) {
    if (countPer[m] <= 0) continue;
    CityDraw d;
    d.model = static_cast<int>(m);
    d.first = cursor;
    d.count = countPer[m];
    cityDraws_.push_back(d);
    writeAt[m] = cursor;
    cursor += countPer[m];
  }
  cityInstData_.assign(static_cast<size_t>(cursor) * 16, 0.0f);
  for (size_t k = 0; k < n; k++) {
    const CityPlan& p = cityPlans_[cityCand_[k].idx];
    const M4 model = matMul(matMul(matTranslate(v3(p.x, 0.0f, p.z)), matRotY(p.heading)),
                            matScale(v3(p.scale, p.scale, p.scale)));
    float* dst = &cityInstData_[static_cast<size_t>(writeAt[p.model]) * 16];
    std::memcpy(dst, model.m, 16 * sizeof(float));
    writeAt[p.model]++;
  }
}

// One draw call per building model. depthOnly reuses the same pass for the sun
// shadow map, so the meshes cast real shadows too.
void Renderer::drawCity(const M4& vp, const V3& eye, const V3& sunN, const V3& fogColor,
                        float day, float night, float sunI, bool depthOnly) {
  if (cityDraws_.empty() || !cityProg_ || !cityInstVbo_) return;
  glUseProgram(cityProg_);
  glUniformMatrix4fv(uCityVp_, 1, GL_FALSE, vp.m);
  glUniform1i(uCityDepth_, depthOnly ? 1 : 0);
  if (!depthOnly) {
    glUniform3f(uCityCam_, eye.x, eye.y, eye.z);
    glUniform3f(uCitySun_, sunN.x, sunN.y, sunN.z);
    glUniform1f(uCitySunI_, sunI);
    glUniform3f(uCityFogColor_, fogColor.x, fogColor.y, fogColor.z);
    glUniform1f(uCityFog_, kFogDensity);
    const V3 dayColor = {0.10f + 0.90f * day, 0.12f + 0.88f * day,
                         0.22f + 0.78f * day};
    glUniform3f(uCityDay_, dayColor.x, dayColor.y, dayColor.z);
    glUniform1f(uCityNight_, night);
    glUniform1i(uCityAlb_, 0);
    glUniform1i(uCityOrm_, 1);
    glUniform1i(uCityNrm_, 2);
  }
  glBindBuffer(GL_ARRAY_BUFFER, cityInstVbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(cityInstData_.size() * sizeof(float)),
               cityInstData_.data(), GL_DYNAMIC_DRAW);

  for (const CityDraw& d : cityDraws_) {
    const ImportedModel& m = imported_[d.model];
    if (!m.resident) continue;   // still streaming in
    if (!depthOnly) {
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, m.alb);
      glActiveTexture(GL_TEXTURE1);
      glBindTexture(GL_TEXTURE_2D, m.orm);
      glActiveTexture(GL_TEXTURE2);
      glBindTexture(GL_TEXTURE_2D, m.nrm);
    }
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(24));
    glBindBuffer(GL_ARRAY_BUFFER, cityInstVbo_);
    for (int c = 0; c < 4; c++) {
      glEnableVertexAttribArray(8 + c);
      glVertexAttribPointer(8 + c, 4, GL_FLOAT, GL_FALSE, 64,
                            reinterpret_cast<void*>(static_cast<size_t>(d.first) * 64 +
                                                   static_cast<size_t>(c) * 16));
      glVertexAttribDivisor(8 + c, 1);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glDrawElementsInstanced(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr, d.count);
  }
  for (int i = 8; i <= 11; i++) {
    glVertexAttribDivisor(i, 0);
    glDisableVertexAttribArray(i);
  }
  glDisableVertexAttribArray(0);
  glDisableVertexAttribArray(1);
  glDisableVertexAttribArray(4);
  glActiveTexture(GL_TEXTURE0);
}

void Renderer::makeExplosionTexture() {  const int S = 64;
  std::vector<uint8_t> pix(S * S * 4, 0);
  for (int y = 0; y < S; y++) {
    for (int x = 0; x < S; x++) {
      const float dx = (x + 0.5f) / S * 2.0f - 1.0f;
      const float dy = (y + 0.5f) / S * 2.0f - 1.0f;
      const float r = std::sqrt(dx * dx + dy * dy);
      float a = clampf(1.0f - r, 0.0f, 1.0f);
      a = a * a;
      // fire colour: yellow core -> orange -> red edge
      float rr = 1.0f, gg = 0.9f, bb = 0.3f;
      if (r > 0.35f) { rr = 1.0f; gg = 0.45f; bb = 0.1f; }
      if (r > 0.7f) { rr = 0.7f; gg = 0.15f; bb = 0.05f; }
      const int i = (y * S + x) * 4;
      pix[i + 0] = static_cast<uint8_t>(rr * 255);
      pix[i + 1] = static_cast<uint8_t>(gg * 255);
      pix[i + 2] = static_cast<uint8_t>(bb * 255);
      pix[i + 3] = static_cast<uint8_t>(a * 255);
    }
  }
  glGenTextures(1, &expTex_);
  glBindTexture(GL_TEXTURE_2D, expTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               pix.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Renderer::updateExplosions(const Game& game, float timeSeconds) {
  // Demo: place one explosion near the player on the first frame.
  if (!explodedOnce_) {
    explosions_.push_back({game.px + 15.0f, 0.5f, game.pz + 8.0f, timeSeconds, 6.0f});
    explosions_.push_back({game.px - 12.0f, 0.5f, game.pz - 18.0f, timeSeconds + 0.6f,
                          4.0f});
    explodedOnce_ = true;
  }
  // Crash trigger.
  const float sp = game.speedKmh();
  if (prevSpeed_ > 40.0f && sp < 8.0f) {
    explosions_.push_back({game.px, 0.5f, game.pz, timeSeconds, 5.0f});
  }
  prevSpeed_ = sp;
  // Remove old explosions.
  for (size_t i = 0; i < explosions_.size();) {
    if (timeSeconds - explosions_[i].start > 2.5f) {
      explosions_.erase(explosions_.begin() + i);
    } else {
      ++i;
    }
  }
}

void Renderer::drawExplosions(const M4& vp, const V3& eye, float timeSeconds) {
  if (explosions_.empty() || !expTex_ || !glowProg_) return;
  glUseProgram(glowProg_);
  glUniformMatrix4fv(uGlowMvp_, 1, GL_FALSE, vp.m);
  glUniform3f(uGlowCam_, eye.x, eye.y, eye.z);
  glUniform1f(uGlowFog_, kFogDensity);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, expTex_);
  // glowProg_ samples texture? check: glowProg_ may not sample texture. We'll set uniform if exists.
  GLint tloc = glGetUniformLocation(glowProg_, "uTex");
  if (tloc >= 0) glUniform1i(tloc, 0);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE);
  glDepthMask(GL_FALSE);
  std::vector<float> v;
  for (const Explosion& e : explosions_) {
    const float age = timeSeconds - e.start;
    if (age < 0.0f || age > 2.5f) continue;
    const float t = age / 2.5f;
    const float size = e.scale * (0.4f + 0.6f * t);
    const float alpha = (1.0f - t) * (1.0f - t);
    // billboard basis
    V3 fwd = normalize(v3(eye.x - e.x, eye.y - (e.y + size * 0.5f), eye.z - e.z));
    V3 up = v3(0, 1, 0);
    V3 right = normalize(cross(up, fwd));
    V3 upv = cross(fwd, right);
    auto vert = [&](float sx, float sy) {
      const float px = e.x + (right.x * sx + upv.x * sy) * size;
      const float py = e.y + (right.y * sx + upv.y * sy) * size;
      const float pz = e.z + (right.z * sx + upv.z * sy) * size;
      // pos3, uv2, color4
      v.push_back(px); v.push_back(py); v.push_back(pz);
      v.push_back(sx > 0 ? 1.0f : 0.0f);
      v.push_back(sy > 0 ? 1.0f : 0.0f);
      v.push_back(1.0f); v.push_back(0.6f * alpha + 0.2f);
      v.push_back(0.2f * alpha);
      v.push_back(alpha);
    };
    vert(-1, -1); vert(1, -1); vert(1, 1);
    vert(-1, -1); vert(1, 1); vert(-1, 1);
  }
  if (!v.empty()) {
    glBindBuffer(GL_ARRAY_BUFFER, glowVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(float)),
                 v.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 36, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size() / 9));
    glDisableVertexAttribArray(3);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(0);
  }
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

// Street lights: a warm pool on the road plus the glowing lamp head, and a few
// neon shop colours in between. Built near the player, only after dark.
void Renderer::buildLampVertices(const Game& game) {
  lampVerts_.clear();
  postVerts_.clear();
  if (game.timeOfDay < 18.2f && game.timeOfDay > 6.0f) return;
  const MapData& map = game.map;
  const float camX = game.camX, camZ = game.camZ;
  float fx = game.px - camX, fz = game.pz - camZ;
  const float fl = std::hypot(fx, fz);
  if (fl < 0.001f) return;
  fx /= fl;
  fz /= fl;
  const float rx = -fz, rz = fx;   // camera right, for the lamp-head billboards

  uint32_t seed = 99173u;
  auto rnd = [&seed]() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (seed & 0xFFFFFF) / 16777215.0f;
  };

  auto pool = [&](float x, float z, float radius, const float* col, float a) {
    const float y = 0.16f;
    const float x0 = x - radius, z0 = z - radius, x1 = x + radius, z1 = z + radius;
    auto v = [&](float px, float pz, float u, float vv) {
      lampVerts_.push_back(px);
      lampVerts_.push_back(y);
      lampVerts_.push_back(pz);
      lampVerts_.push_back(u);
      lampVerts_.push_back(vv);
      lampVerts_.push_back(col[0]);
      lampVerts_.push_back(col[1]);
      lampVerts_.push_back(col[2]);
      lampVerts_.push_back(a);
    };
    v(x0, z0, 0.0f, 0.0f);
    v(x1, z0, 1.0f, 0.0f);
    v(x1, z1, 1.0f, 1.0f);
    v(x0, z0, 0.0f, 0.0f);
    v(x1, z1, 1.0f, 1.0f);
    v(x0, z1, 0.0f, 1.0f);
  };
  auto head = [&](float x, float y, float z, float size, const float* col, float a) {
    const float w = size * 0.5f;
    auto v = [&](float ox, float oy, float u, float vv) {
      lampVerts_.push_back(x + rx * ox);
      lampVerts_.push_back(y + oy);
      lampVerts_.push_back(z + rz * ox);
      lampVerts_.push_back(u);
      lampVerts_.push_back(vv);
      lampVerts_.push_back(col[0]);
      lampVerts_.push_back(col[1]);
      lampVerts_.push_back(col[2]);
      lampVerts_.push_back(a);
    };
    v(-w, -w, 0.0f, 0.0f);
    v(w, -w, 1.0f, 0.0f);
    v(w, w, 1.0f, 1.0f);
    v(-w, -w, 0.0f, 0.0f);
    v(w, w, 1.0f, 1.0f);
    v(-w, w, 0.0f, 1.0f);
  };

  int lamps = 0;
  for (const Road& rd : map.roads) {
    if (rd.cls > ROAD_TERTIARY) continue;
    const float half = map.roadWidth(rd.cls) * 0.5f;
    int side = 1;
    for (uint32_t k = 0; k + 1 < rd.ptCount; k++) {
      const RoadPt& a = map.roadPts[rd.firstPt + k];
      const RoadPt& b = map.roadPts[rd.firstPt + k + 1];
      const float dx = b.x - a.x, dz = b.z - a.z;
      const float len = std::hypot(dx, dz);
      if (len < 12.0f) continue;
      const float ux = dx / len, uz = dz / len;
      const float nx = -uz, nz = ux;
      for (float s = 8.0f; s < len - 2.0f; s += 24.0f) {
        const float off = half + 1.0f;
        const float x = a.x + ux * s + nx * off * side;
        const float z = a.z + uz * s + nz * off * side;
        side = -side;
        const float ddx = x - camX, ddz = z - camZ;
        if (ddx * ddx + ddz * ddz > 220.0f * 220.0f) continue;
        float col[3];
        const float r = rnd();
        if (r > 0.97f) {
          col[0] = 0.30f; col[1] = 0.82f; col[2] = 1.00f;   // cool LED
        } else if (r > 0.93f) {
          col[0] = 1.00f; col[1] = 0.26f; col[2] = 0.62f;   // neon sign
        } else if (r > 0.70f) {
          col[0] = 1.00f; col[1] = 0.82f; col[2] = 0.56f;   // white-warm
        } else {
          col[0] = 1.00f; col[1] = 0.64f; col[2] = 0.28f;   // sodium
        }
        const float inten = 0.30f + 0.18f * rnd();
        pool(x, z, 6.0f + rnd() * 1.4f, col, inten);
        head(x, 7.2f, z, 2.2f, col, inten * 2.0f);
        // Shop signs: a few tall coloured panels above the pavement.
        if (rnd() < 0.18f) {
          float sc[3];
          const float sr = rnd();
          if (sr < 0.33f) {
            sc[0] = 1.0f; sc[1] = 0.22f; sc[2] = 0.62f;
          } else if (sr < 0.66f) {
            sc[0] = 0.25f; sc[1] = 0.86f; sc[2] = 1.0f;
          } else {
            sc[0] = 1.0f; sc[1] = 0.78f; sc[2] = 0.20f;
          }
          head(x - nx * 1.6f * side, 5.4f, z - nz * 1.6f * side, 4.0f, sc, 0.30f);
        }
        // Thin dark pole so the lamp reads as a real street light.
        {
          const float ph = 7.2f, pw = 0.09f;
          auto v = [&](float ox, float y, float u, float vv, float shade) {
            postVerts_.push_back(x + rx * ox);
            postVerts_.push_back(y);
            postVerts_.push_back(z + rz * ox);
            postVerts_.push_back(u);
            postVerts_.push_back(vv);
            postVerts_.push_back(shade);
            postVerts_.push_back(shade);
            postVerts_.push_back(shade * 1.08f);
          };
          v(-pw, 0.0f, -1.0f, -1.0f, 0.30f);
          v(pw, 0.0f, -1.0f, -1.0f, 0.30f);
          v(pw, ph, -1.0f, -1.0f, 0.30f);
          v(-pw, 0.0f, -1.0f, -1.0f, 0.30f);
          v(pw, ph, -1.0f, -1.0f, 0.30f);
          v(-pw, ph, -1.0f, -1.0f, 0.30f);
        }
        if (++lamps > 360) return;
      }
    }
  }
}

void Renderer::buildShadowVertices(const Game& game) {
  shadowVerts_.clear();
  auto blob = [&](float cx, float cz, float heading, float halfLen, float halfWid) {
    const float s = std::sin(heading), c = std::cos(heading);
    // forward = (sin, cos), right = (cos, -sin)
    const float fx = s * halfLen, fz = c * halfLen;
    const float gx = c * halfWid, gz = -s * halfWid;
    const float y = 0.075f;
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
  blob(game.px, game.pz, game.heading, pd.length * 0.5f + 0.15f, pd.width * 0.5f + 0.15f);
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
  {5,3,7,2,5},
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

// 5x7 font for the title logo. Five columns per glyph, bit 0 = left column.
static const unsigned char kFont5x7[][7] = {
  {14,17,17,31,17,17,17},   // A
  {30,17,17,30,17,17,30},   // B
  {14,17,16,16,16,17,14},   // C
  {30,17,17,17,17,17,30},   // D
  {31,16,16,30,16,16,31},   // E
  {31,16,16,30,16,16,16},   // F
  {14,17,16,23,17,17,15},   // G
  {17,17,17,31,17,17,17},   // H
  {14,4,4,4,4,4,14},        // I
  {7,2,2,2,2,18,12},        // J
  {17,18,20,24,20,18,17},   // K
  {16,16,16,16,16,16,31},   // L
  {17,27,21,21,17,17,17},   // M
  {17,25,21,19,17,17,17},   // N
  {14,17,17,17,17,17,14},   // O
  {30,17,17,30,16,16,16},   // P
  {14,17,17,17,21,18,13},   // Q
  {30,17,17,30,20,18,17},   // R
  {15,16,16,14,1,1,30},     // S
  {31,4,4,4,4,4,4},         // T
  {17,17,17,17,17,17,14},   // U
  {17,17,17,17,17,10,4},    // V
  {17,17,17,21,21,27,17},   // W
  {17,17,10,4,10,17,17},    // X
  {17,17,10,4,4,4,4},       // Y
  {31,1,2,4,8,16,31},       // Z
  {14,19,21,21,25,17,14},   // 0
  {4,12,4,4,4,4,14},        // 1
  {14,17,1,6,8,16,31},      // 2
  {31,2,4,2,1,17,14},       // 3
  {2,6,10,18,31,2,2},       // 4
  {31,16,30,1,1,17,14},     // 5
  {6,8,16,30,17,17,14},     // 6
  {31,1,2,4,8,8,8},         // 7
  {14,17,17,14,17,17,14},   // 8
  {14,17,17,15,1,2,12},     // 9
  {0,0,0,0,0,0,0},          // space
  {0,0,0,31,0,0,0},         // -
  {0,0,0,0,0,0,4},          // .
  {1,2,2,4,8,8,16},         // /
  {2,4,8,8,8,4,2},          // (
  {8,4,2,2,2,4,8},          // )
};
static const char kFont5x7Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -./()";

int glyph5x7(char c) {
  if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  for (int i = 0; kFont5x7Chars[i]; ++i) {
    if (kFont5x7Chars[i] == c) return i;
  }
  return -1;
}

// Whole-city map view: the full map fits the screen with a small margin.
struct MapView {
  float cx = 0, cz = 0, halfX = 1, halfZ = 1;
};

MapView fullMapView(const MapData& map, float aspect) {
  MapView v;
  float w = map.maxX - map.minX, h = map.maxZ - map.minZ;
  if (!(w > 1.0f)) w = 1.0f;
  if (!(h > 1.0f)) h = 1.0f;
  v.cx = (map.minX + map.maxX) * 0.5f;
  v.cz = (map.minZ + map.maxZ) * 0.5f;
  // 6% margin, so the city edge is not right on the screen border.
  v.halfX = w * 0.53f;
  v.halfZ = h * 0.53f;
  // Fit both axes to the screen shape: the smaller one grows.
  if (aspect > 0.0f) {
    if (v.halfX < v.halfZ * aspect) v.halfX = v.halfZ * aspect;
    else v.halfZ = v.halfX / aspect;
  }
  return v;
}

}  // namespace

// Whole city on screen: the player taps the minimap to open it.
void Renderer::drawFullMap(const Game& game) {
  if (minimapVerts_ <= 0 || width_ <= 0 || height_ <= 0) return;
  float prevClear[4] = {0, 0, 0, 1};
  glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
  glEnable(GL_SCISSOR_TEST);
  glScissor(0, 0, width_, height_);
  glClearColor(0.09f, 0.11f, 0.13f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
  glViewport(0, 0, width_, height_);
  glDisable(GL_DEPTH_TEST);   // the map overlay is always on top
  // World +Z is south: pass south as the bottom edge so north points up.
  const MapView mv = fullMapView(game.map, aspect());
  const M4 mm = matOrtho(mv.cx - mv.halfX, mv.cx + mv.halfX, mv.cz + mv.halfZ,
                         mv.cz - mv.halfZ, -100.0f, 100.0f);
  glUseProgram(hudProg_);
  glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, mm.m);
  glBindBuffer(GL_ARRAY_BUFFER, minimapVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
  glDrawArrays(GL_TRIANGLES, 0, minimapVerts_);
  glDisableVertexAttribArray(3);
  glDisableVertexAttribArray(0);
  glEnable(GL_DEPTH_TEST);
}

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

  // ---------------- title / login screen ---------------------------------
  // Built from HUD quads, so it needs no image file and no extra shader.
  if (hud.title) {
    // Sky: night blue at the top, a warm sunset over the river.
    const int bands = static_cast<int>(std::max(48.0f, ax * 56.0f));
    for (int i = 0; i < bands; i++) {
      const float t = static_cast<float>(i) / static_cast<float>(bands - 1);
      const float y = -1.0f + 2.0f * t;
      float r, g, b;
      if (t < 0.58f) {
        const float k = t / 0.58f;
        r = lerpf(0.03f, 0.80f, k * k);
        g = lerpf(0.05f, 0.42f, k * k);
        b = lerpf(0.15f, 0.20f, k);
      } else {
        const float k = (t - 0.58f) / 0.42f;
        r = lerpf(0.80f, 0.07f, k);
        g = lerpf(0.42f, 0.07f, k);
        b = lerpf(0.20f, 0.10f, k);
      }
      quad(-ax - 0.01f, y, ax * 2.0f + 0.02f, 2.0f / bands + 0.006f, r, g, b, 1.0f);
    }
    // Low sun over the river.
    disc(ax * 0.58f, -0.10f, 0.34f, 1.0f, 0.58f, 0.24f, 0.75f, 44);
    disc(ax * 0.58f, -0.10f, 0.24f, 1.0f, 0.82f, 0.44f, 0.65f, 44);
    // City skyline with a few lit windows.
    uint32_t hs = 0x7F4A7C15u;
    auto hr = [&hs]() {
      hs ^= hs << 13;
      hs ^= hs >> 17;
      hs ^= hs << 5;
      return static_cast<float>(hs & 0xFFFFu) / 65535.0f;
    };
    for (float bx = -ax - 0.02f; bx < ax + 0.02f;) {
      const float bw = 0.05f + hr() * 0.12f;
      const float bh = 0.10f + hr() * 0.30f;
      const float sk = 0.035f + hr() * 0.035f;
      quad(bx, -0.44f, bw, bh, sk, sk * 1.05f, sk * 1.35f, 0.97f);
      const int cols = static_cast<int>(bw / 0.026f);
      const int rows = static_cast<int>(bh / 0.050f);
      for (int cy = 0; cy < rows; cy++) {
        for (int cx = 0; cx < cols; cx++) {
          if (hr() > 0.20f) continue;
          quad(bx + 0.008f + cx * 0.026f, -0.44f + 0.014f + cy * 0.050f, 0.010f,
               0.016f, 1.0f, 0.78f, 0.40f, 0.35f + hr() * 0.30f);
        }
      }
      bx += bw + 0.008f;
    }
    // Road at the bottom, with a warm kerb line.
    quad(-ax - 0.01f, -1.02f, ax * 2.0f + 0.02f, 0.59f, 0.055f, 0.060f, 0.075f, 1.0f);
    quad(-ax - 0.01f, -0.452f, ax * 2.0f + 0.02f, 0.010f, 0.88f, 0.64f, 0.30f, 0.55f);
    // Soft dark panel so the logo stays readable.
    quadN(-1.0f, 0.06f, 2.0f, 0.80f, 0.01f, 0.02f, 0.04f, 0.26f);

    // Logo text in the 5x7 font, centred and fitted to the screen width.
    auto titleText = [&](const char* s, float y, float maxW, float maxPx, float r,
                         float g, float b, float a) {
      const float n = static_cast<float>(std::strlen(s));
      const float adv = 6.0f;
      const float fit = std::min(maxW, ax * 1.86f);
      const float px = std::min(maxPx, fit / std::max(n * adv, 1.0f));
      const float w = (n * adv - 1.0f) * px;
      const float x = -w * 0.5f;
      auto draw = [&](float ox, float oy, float cr, float cg, float cb, float ca) {
        float cx = x + ox;
        for (const char* p = s; *p; ++p) {
          const int gi = glyph5x7(*p);
          if (gi < 0) {
            cx += px * adv;
            continue;
          }
          for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
              if (!(kFont5x7[gi][row] & (1u << (4 - col)))) continue;
              quad(cx + col * px, y + (6 - row) * px + oy, px * 1.04f, px * 1.04f, cr,
                   cg, cb, ca);
            }
          }
          cx += px * adv;
        }
      };
      draw(px * 1.1f, -px * 1.1f, 0.01f, 0.01f, 0.02f, 0.92f);
      draw(0.0f, 0.0f, r, g, b, a);
    };

    // Cambodian flag ribbon under the city name.
    const float flagW = std::min(1.52f, ax * 1.80f);
    quad(-flagW * 0.5f, 0.620f, flagW, 0.018f, 0.05f, 0.19f, 0.62f, 0.96f);
    quad(-flagW * 0.5f, 0.638f, flagW, 0.052f, 0.72f, 0.05f, 0.10f, 0.97f);
    quad(-flagW * 0.5f, 0.690f, flagW, 0.018f, 0.05f, 0.19f, 0.62f, 0.96f);

    titleText("CITY DRIVING", 0.905f, 0.66f, 0.0068f, 0.96f, 0.80f, 0.36f, 1.0f);
    titleText("PHNOM PENH", 0.715f, 1.62f, 0.0260f, 0.97f, 0.98f, 1.0f, 1.0f);
    titleText("DRIVE", 0.280f, 1.35f, 0.0480f, 0.99f, 0.82f, 0.30f, 1.0f);
    titleText("PHNOM PENH - CAMBODIA", 0.185f, 0.92f, 0.0045f, 0.92f, 0.94f, 0.97f, 0.95f);
    if (hud.loading) {
      const float p = std::fmod(hud.titleTime * 0.35f, 1.0f);
      quad(-0.55f, 0.130f, 1.10f, 0.012f, 1.0f, 1.0f, 1.0f, 0.18f);
      quad(-0.55f, 0.130f, 1.10f * p, 0.012f, 1.0f, 0.80f, 0.32f, 0.95f);
    }

    // Start button, pulsing so it reads as the one thing to tap.
    const float bw = std::min(1.02f, ax * 1.55f);
    const float bx = -bw * 0.5f;
    const float by = -0.560f;
    const float bh = 0.150f;
    const float pulse = 0.62f + 0.38f * std::sin(hud.titleTime * 3.0f);
    panel(bx - 0.008f, by - 0.008f, bw + 0.016f, bh + 0.016f, 0.99f, 0.80f, 0.33f,
          pulse);
    panel(bx, by, bw, bh, 0.085f, 0.095f, 0.125f, 0.99f);
    titleText("TAP TO START", by + 0.025f, bw * 0.72f, 0.0130f, 1.0f, 0.86f, 0.42f,
              0.60f + 0.40f * pulse);
    titleText("DRAG TO LOOK - PINCH TO ZOOM", -0.735f, 0.86f, 0.0040f, 0.86f, 0.89f,
              0.93f, 0.90f);
    titleText("MAP (C) OPENSTREETMAP - 3D MODELS CC0", -0.905f, 0.90f, 0.0034f, 0.72f,
              0.76f, 0.82f, 0.85f);
    text("V2.7", ax - 0.17f, 0.930f, 0.0075f, 0.85f, 0.88f, 0.92f, 0.80f);
    return;
  }

  // ---------------- full city map (opened by a tap on the minimap) --------
  if (hud.fullMap) {
    const MapView mv = fullMapView(game.map, ax);
    quadN(-1.0f, 0.88f, 2.0f, 0.12f, 0.02f, 0.03f, 0.05f, 0.90f);    // top bar
    quadN(-1.0f, -1.0f, 2.0f, 0.10f, 0.02f, 0.03f, 0.05f, 0.90f);    // bottom bar
    quadN(-1.0f, 0.968f, 2.0f, 0.006f, 0.90f, 0.92f, 0.95f, 0.70f);  // border
    quadN(-1.0f, -0.906f, 2.0f, 0.006f, 0.90f, 0.92f, 0.95f, 0.70f);
    text("PHNOM PENH", -ax + 0.06f, 0.925f, 0.0110f, 1, 1, 1, 0.98f);
    text("FULL MAP", -ax + 0.06f, 0.895f, 0.0060f, 0.70f, 0.84f, 0.98f, 0.95f);
    text("TAP TO CLOSE", ax - 0.06f - textWidth("TAP TO CLOSE", 0.0070f), 0.928f, 0.0070f,
         0.95f, 0.95f, 0.95f, 0.95f);
    text("TAP ANYWHERE TO CLOSE THE MAP", -textWidth("TAP ANYWHERE TO CLOSE THE MAP", 0.0065f) * 0.5f,
         -0.960f, 0.0065f, 0.92f, 0.94f, 0.96f, 0.95f);
    // North marker on the left edge of the map area.
    {
      const float nx = -ax + 0.045f, ny = 0.80f;
      tri(nx, ny + 0.030f, nx - 0.016f, ny, nx + 0.016f, ny, 1, 1, 1, 0.92f);
      text("N", nx - 0.008f, ny - 0.028f, 0.0062f, 1, 1, 1, 0.92f);
    }
    // Player position on the map (same projection as drawFullMap).
    {
      const float xl = mv.cx - mv.halfX, zb = mv.cz + mv.halfZ;
      const float nx = ((game.px - xl) / (2.0f * mv.halfX)) * 2.0f - 1.0f;
      const float ny = ((zb - game.pz) / (2.0f * mv.halfZ)) * 2.0f - 1.0f;
      const float hx = nx * ax, hy = ny;
      disc(hx, hy, 0.030f, 0.08f, 0.09f, 0.11f, 0.60f, 18);
      disc(hx, hy, 0.014f, 1.0f, 0.86f, 0.16f, 0.98f, 16);
      tri(hx, hy + 0.042f, hx - 0.019f, hy + 0.006f, hx + 0.019f, hy + 0.006f, 1.0f, 0.86f,
          0.16f, 0.98f);
    }
    return;
  }

  // ---------------- health + armor bars (GTA style, top right) ----------
  auto vitalBars = [&]() {
    const float bw = 0.300f, bh = 0.026f;
    const float bx = ax - 0.075f - bw;
    const float by = 0.660f;
    const float hp = clampf(hud.health, 0.0f, 1.0f);
    const float ar = clampf(hud.armor, 0.0f, 1.0f);
    quad(bx - 0.012f, by - 0.012f, bw + 0.024f, 0.098f, 0.02f, 0.03f, 0.04f, 0.62f);
    // Armor on top, health under it, like the bar under the wanted stars.
    quad(bx, by + 0.050f, bw, bh, 0.08f, 0.09f, 0.11f, 0.85f);
    quad(bx, by + 0.050f, bw * ar, bh, 0.42f, 0.66f, 0.96f, 0.96f);
    quad(bx, by, bw, bh, 0.08f, 0.09f, 0.11f, 0.85f);
    quad(bx, by, bw * hp, bh, hp < 0.30f ? 0.97f : 0.84f, hp < 0.30f ? 0.18f : 0.20f,
         0.16f, 0.98f);
  };

  if (hud.onFoot) {
    // ---------------- walk stick (bottom left) ----------------
    const float wx0 = -ax + 0.30f, wy0 = 0.06f, wr0 = 0.185f;
    disc(wx0, wy0, wr0, 0.10f, 0.11f, 0.13f, 0.42f, 22);
    arc(wx0, wy0, wr0 * 0.90f, wr0, 0.0f, 6.2831853f, 0.75f, 0.78f, 0.82f, 0.55f);
    const bool moving = std::fabs(hud.moveX) > 0.05f || std::fabs(hud.moveZ) > 0.05f;
    disc(wx0 + hud.moveX * wr0 * 0.46f, wy0 + hud.moveZ * wr0 * 0.46f, wr0 * 0.42f,
         moving ? 0.86f : 0.62f, moving ? 0.88f : 0.66f, moving ? 0.92f : 0.70f, 0.72f,
         18);
    tri(wx0, wy0 + wr0 * 0.76f, wx0 - wr0 * 0.17f, wy0 + wr0 * 0.52f, wx0 + wr0 * 0.17f,
        wy0 + wr0 * 0.52f, 0.95f, 0.96f, 0.98f, 0.85f);
    tri(wx0, wy0 - wr0 * 0.76f, wx0 - wr0 * 0.17f, wy0 - wr0 * 0.52f, wx0 + wr0 * 0.17f,
        wy0 - wr0 * 0.52f, 0.95f, 0.96f, 0.98f, 0.85f);
    tri(wx0 - wr0 * 0.76f, wy0, wx0 - wr0 * 0.52f, wy0 + wr0 * 0.17f, wx0 - wr0 * 0.52f,
        wy0 - wr0 * 0.17f, 0.95f, 0.96f, 0.98f, 0.85f);
    tri(wx0 + wr0 * 0.76f, wy0, wx0 + wr0 * 0.52f, wy0 + wr0 * 0.17f, wx0 + wr0 * 0.52f,
        wy0 - wr0 * 0.17f, 0.95f, 0.96f, 0.98f, 0.85f);
    text(hud.swimming ? "SWIM" : "WALK", wx0 - textWidth(hud.swimming ? "SWIM" : "WALK", 0.0066f) * 0.5f,
         wy0 - wr0 - 0.100f, 0.0066f, 0.95f, 0.96f, 0.98f, 0.95f);

    // ---------------- ENTER CAR ----------------
    const float ex = ax - 0.30f, ey = -0.12f, er = 0.14f;
    disc(ex, ey, er, hud.enterHeld ? 0.30f : 0.13f, hud.enterHeld ? 0.62f : 0.16f,
         hud.enterHeld ? 0.42f : 0.18f, 0.72f, 22);
    arc(ex, ey, er * 0.87f, er, 0.0f, 6.2831853f, 0.90f, 0.93f, 0.96f, 0.60f);
    quad(ex - er * 0.62f, ey - er * 0.34f, er * 1.24f, er * 0.36f, 1, 1, 1, 0.92f);
    quad(ex - er * 0.46f, ey + er * 0.06f, er * 0.92f, er * 0.30f, 1, 1, 1, 0.92f);
    disc(ex - er * 0.44f, ey - er * 0.42f, er * 0.16f, 0.06f, 0.07f, 0.08f, 0.9f, 10);
    disc(ex + er * 0.44f, ey - er * 0.42f, er * 0.16f, 0.06f, 0.07f, 0.08f, 0.9f, 10);
    text("ENTER CAR", ex - textWidth("ENTER CAR", 0.0058f) * 0.5f, ey - er - 0.036f, 0.0058f,
         0.96f, 0.97f, 0.98f, 0.95f);

    // ---------------- JUMP ----------------
    const float jx = ax - 0.30f, jy = -0.52f, jr = 0.13f;
    disc(jx, jy, jr, hud.jumpHeld ? 0.34f : 0.14f, hud.jumpHeld ? 0.06f : 0.06f,
         hud.jumpHeld ? 0.06f : 0.07f, 0.82f, 24);
    arc(jx, jy, jr * 0.86f, jr, 0.0f, 6.2831853f, hud.jumpHeld ? 1.0f : 0.86f,
        hud.jumpHeld ? 0.32f : 0.22f, hud.jumpHeld ? 0.22f : 0.20f, 0.95f);
    // A small stick figure.
    disc(jx, jy + jr * 0.42f, jr * 0.15f, 1, 1, 1, 0.92f, 12);
    quad(jx - jr * 0.05f, jy - jr * 0.18f, jr * 0.10f, jr * 0.58f, 1, 1, 1, 0.92f);
    quad(jx - jr * 0.36f, jy + jr * 0.12f, jr * 0.72f, jr * 0.10f, 1, 1, 1, 0.92f);
    text("JUMP", jx - textWidth("JUMP", 0.0058f) * 0.5f, jy - jr - 0.034f, 0.0058f, 0.96f,
         0.97f, 0.98f, 0.95f);

    // ---------------- RUN ----------------
    const float rx3 = ax - 0.66f, ry3 = -0.70f, rr3 = 0.13f;
    disc(rx3, ry3, rr3, hud.runHeld ? 0.10f : 0.06f, hud.runHeld ? 0.40f : 0.26f,
         hud.runHeld ? 0.12f : 0.09f, 0.82f, 24);
    arc(rx3, ry3, rr3 * 0.86f, rr3, 0.0f, 6.2831853f, hud.runHeld ? 0.30f : 0.22f,
        hud.runHeld ? 0.94f : 0.72f, hud.runHeld ? 0.36f : 0.30f, 0.95f);
    disc(rx3 - rr3 * 0.10f, ry3 + rr3 * 0.44f, rr3 * 0.15f, 1, 1, 1, 0.92f, 12);
    quad(rx3 - rr3 * 0.16f, ry3 - rr3 * 0.20f, rr3 * 0.12f, rr3 * 0.62f, 1, 1, 1, 0.92f);
    quad(rx3 + rr3 * 0.02f, ry3 - rr3 * 0.42f, rr3 * 0.34f, rr3 * 0.10f, 1, 1, 1, 0.92f);
    text("SPRINT", rx3 - textWidth("SPRINT", 0.0058f) * 0.5f, ry3 - rr3 - 0.034f, 0.0058f,
         0.96f, 0.97f, 0.98f, 0.95f);

    // ---------------- PUNCH (fist, like GTA) ----------------
    const float fx4 = ax - 0.74f, fy4 = -0.34f, fr4 = 0.125f;
    disc(fx4, fy4, fr4, hud.punchHeld ? 0.40f : 0.14f, hud.punchHeld ? 0.20f : 0.17f,
         hud.punchHeld ? 0.14f : 0.20f, 0.82f, 24);
    arc(fx4, fy4, fr4 * 0.86f, fr4, 0.0f, 6.2831853f, hud.punchHeld ? 1.0f : 0.90f,
        hud.punchHeld ? 0.86f : 0.78f, hud.punchHeld ? 0.42f : 0.34f, 0.95f);
    // Palm, four knuckles and a thumb.
    quad(fx4 - fr4 * 0.40f, fy4 - fr4 * 0.32f, fr4 * 0.80f, fr4 * 0.46f, 1, 1, 1, 0.92f);
    for (int k = 0; k < 4; k++) {
      quad(fx4 - fr4 * 0.40f + k * fr4 * 0.21f, fy4 + fr4 * 0.10f, fr4 * 0.17f,
           fr4 * 0.24f, 1, 1, 1, 0.92f);
    }
    quad(fx4 - fr4 * 0.54f, fy4 - fr4 * 0.14f, fr4 * 0.16f, fr4 * 0.26f, 1, 1, 1, 0.92f);
    text("PUNCH", fx4 - textWidth("PUNCH", 0.0058f) * 0.5f, fy4 - fr4 - 0.034f, 0.0058f,
         0.96f, 0.97f, 0.98f, 0.95f);
    vitalBars();

    if (hud.swimming) {
      text("SWIMMING", -textWidth("SWIMMING", 0.0080f) * 0.5f, 0.60f, 0.0080f, 0.62f, 0.86f,
           1.0f, 0.95f);
    }
    return;
  }

  // ---------------- speedometer (bottom left) ----------------
  const float kmh = std::fabs(game.speedKmh());
  const float frac = clampf(kmh / 160.0f, 0.0f, 1.0f);
  const float sx = -ax + 0.30f, sy = -0.60f, sr = 0.205f;
  disc(sx, sy, sr * 1.10f, 0.03f, 0.04f, 0.05f, 0.55f, 22);
  disc(sx, sy, sr * 0.99f, 0.09f, 0.10f, 0.12f, 0.72f, 22);
  const float a0 = 3.665f, a1 = -0.524f;   // 210 deg -> -30 deg, sweeping over the top
  arc(sx, sy, sr * 0.74f, sr * 0.94f, a0, a1, 0.16f, 0.17f, 0.19f, 0.95f);
  // Red zone in the last fifth, filled part bright green to red.
  const float ar0 = a0 + (a1 - a0) * 0.82f;
  arc(sx, sy, sr * 0.74f, sr * 0.94f, ar0, a1, 0.86f, 0.16f, 0.14f, 0.95f);
  const float af = a0 + (a1 - a0) * frac;
  const float cR = frac < 0.55f ? 0.30f : (frac < 0.8f ? 0.98f : 0.95f);
  const float cG = frac < 0.55f ? 0.90f : (frac < 0.8f ? 0.78f : 0.24f);
  arc(sx, sy, sr * 0.74f, sr * 0.94f, a0, af, cR, cG, 0.32f, 1.0f);
  for (int i = 0; i <= 10; i++) {
    const float aa = a0 + (a1 - a0) * (i / 10.0f);
    const float c0 = std::cos(aa), s0 = std::sin(aa);
    const float r0 = sr * (i % 5 == 0 ? 0.52f : 0.60f), r1 = sr * 0.70f;
    tri(sx + c0 * r0, sy + s0 * r0, sx + c0 * r1, sy + s0 * r1,
        sx + c0 * r1 - s0 * 0.005f, sy + s0 * r1 + c0 * 0.005f, 0.85f, 0.87f, 0.90f,
        0.9f);
    tri(sx + c0 * r0, sy + s0 * r0, sx + c0 * r1 - s0 * 0.005f,
        sy + s0 * r1 + c0 * 0.005f, sx + c0 * r0 - s0 * 0.005f,
        sy + s0 * r0 + c0 * 0.005f, 0.85f, 0.87f, 0.90f, 0.9f);
  }
  // Needle.
  {
    const float cn = std::cos(af), sn = std::sin(af);
    tri(sx + cn * sr * 0.62f, sy + sn * sr * 0.62f, sx + cn * sr * 0.30f - sn * 0.010f,
        sy + sn * sr * 0.30f + cn * 0.010f, sx + cn * sr * 0.30f + sn * 0.010f,
        sy + sn * sr * 0.30f - cn * 0.010f, 1.0f, 0.22f, 0.16f, 0.98f);
    disc(sx, sy, sr * 0.13f, 0.90f, 0.90f, 0.94f, 0.95f, 14);
  }
  int value = static_cast<int>(kmh + 0.5f);
  if (value > 999) value = 999;
  {
    const float dw = 0.030f, dh = 0.052f, gap = 0.008f;
    const int digits = value >= 100 ? 3 : (value >= 10 ? 2 : 1);
    const float total = digits * dw + (digits - 1) * gap;
    int v = value;
    for (int i = 0; i < digits; i++) {
      seg(v % 10, sx - total * 0.5f + (digits - 1 - i) * (dw + gap), sy + 0.034f, dw, dh,
          1, 1, 1, 0.98f);
      v /= 10;
    }
    text("KM/H", sx - textWidth("KM/H", 0.0072f) * 0.5f, sy - 0.066f, 0.0072f, 0.80f,
         0.84f, 0.88f, 0.95f);
  }
  // Fuel bar under the speedometer.
  {
    const float fw = 0.34f, fx = sx - fw * 0.5f, fy = sy - 0.135f;
    quad(fx - 0.012f, fy - 0.010f, fw + 0.024f, 0.042f, 0.03f, 0.04f, 0.05f, 0.62f);
    const float fuel = clampf(game.fuel, 0.0f, 1.0f);
    quad(fx, fy, fw, 0.022f, 0.10f, 0.11f, 0.12f, 0.85f);
    quad(fx, fy, fw * fuel, 0.022f, fuel < 0.22f ? 0.95f : 0.28f,
         fuel < 0.22f ? 0.25f : 0.88f, 0.30f, 0.95f);
    quad(fx - 0.034f, fy - 0.004f, 0.020f, 0.030f, 0.86f, 0.88f, 0.90f, 0.92f);
    quad(fx - 0.030f, fy + 0.005f, 0.012f, 0.012f, 0.10f, 0.11f, 0.12f, 0.9f);
  }

  // ---------------- steering pad (left) ----------------
  const float px0 = -ax + 0.30f, py0 = 0.06f, pr = 0.185f;
  disc(px0, py0, pr, 0.10f, 0.11f, 0.13f, 0.42f, 22);
  arc(px0, py0, pr * 0.90f, pr, 0.0f, 6.2831853f, 0.75f, 0.78f, 0.82f, 0.55f);
  disc(px0 + hud.steer * pr * 0.42f, py0, pr * 0.46f, 0.80f, 0.82f, 0.86f, 0.55f, 18);
  // Left / right chevrons.
  tri(px0 - pr * 0.70f, py0, px0 - pr * 0.40f, py0 + pr * 0.20f, px0 - pr * 0.40f,
      py0 - pr * 0.20f, 0.95f, 0.96f, 0.98f, 0.85f);
  tri(px0 + pr * 0.70f, py0, px0 + pr * 0.40f, py0 + pr * 0.20f, px0 + pr * 0.40f,
      py0 - pr * 0.20f, 0.95f, 0.96f, 0.98f, 0.85f);

  // ---------------- action buttons (right) ----------------
  // Gas: big green disc.
  const float gx = ax - 0.30f, gy = -0.55f, gr = 0.185f;
  disc(gx, gy, gr, hud.gasHeld ? 0.32f : 0.16f, hud.gasHeld ? 0.92f : 0.60f,
       hud.gasHeld ? 0.36f : 0.24f, 0.72f, 22);
  arc(gx, gy, gr * 0.88f, gr, 0.0f, 6.2831853f, 0.85f, 0.95f, 0.88f, 0.55f);
  tri(gx, gy + gr * 0.42f, gx - gr * 0.34f, gy - gr * 0.20f, gx + gr * 0.34f,
      gy - gr * 0.20f, 1, 1, 1, 0.9f);
  text("GAS", gx - textWidth("GAS", 0.0058f) * 0.5f, gy - gr - 0.036f, 0.0058f, 0.96f,
       0.97f, 0.98f, 0.95f);
  // Brake.
  const float bx = ax - 0.74f, by = -0.70f, br = 0.135f;
  disc(bx, by, br, hud.brakeHeld ? 0.92f : 0.30f, hud.brakeHeld ? 0.26f : 0.10f,
       hud.brakeHeld ? 0.22f : 0.12f, 0.70f, 20);
  arc(bx, by, br * 0.88f, br, 0.0f, 6.2831853f, 0.95f, 0.88f, 0.88f, 0.5f);
  quad(bx - br * 0.34f, by - br * 0.08f, br * 0.68f, br * 0.16f, 1, 1, 1, 0.9f);
  text("BRAKE", bx - textWidth("BRAKE", 0.0058f) * 0.5f, by - br - 0.034f, 0.0058f, 0.96f,
       0.97f, 0.98f, 0.95f);
  // Car button (enter / exit).
  const float cx2 = ax - 0.30f, cy2 = -0.16f, cr2 = 0.115f;
  disc(cx2, cy2, cr2, 0.12f, 0.13f, 0.15f, 0.62f, 20);
  arc(cx2, cy2, cr2 * 0.86f, cr2, 0.0f, 6.2831853f, 0.90f, 0.92f, 0.95f, 0.55f);
  quad(cx2 - cr2 * 0.55f, cy2 - cr2 * 0.30f, cr2 * 1.10f, cr2 * 0.34f, 1, 1, 1, 0.9f);
  quad(cx2 - cr2 * 0.40f, cy2 + cr2 * 0.04f, cr2 * 0.80f, cr2 * 0.26f, 1, 1, 1, 0.9f);
  text("EXIT", cx2 - textWidth("EXIT", 0.0058f) * 0.5f, cy2 - cr2 - 0.034f, 0.0058f, 0.96f,
       0.97f, 0.98f, 0.95f);

  // PLACE: jump to the next real Phnom Penh site (tour, one tap per place).
  {
    const float plx = ax - 0.60f, ply = -0.30f, plr = 0.085f;
    disc(plx, ply, plr, 0.10f, 0.13f, 0.18f, 0.62f, 20);
    arc(plx, ply, plr * 0.86f, plr, 0.0f, 6.2831853f, 0.86f, 0.75f, 0.36f, 0.55f);
    // Map-pin glyph.
    disc(plx, ply + plr * 0.16f, plr * 0.30f, 1.0f, 0.86f, 0.42f, 0.95f, 14);
    tri(plx, ply - plr * 0.52f, plx - plr * 0.22f, ply - plr * 0.02f, plx + plr * 0.22f,
        ply - plr * 0.02f, 1.0f, 0.86f, 0.42f, 0.95f);
    disc(plx, ply + plr * 0.16f, plr * 0.11f, 0.10f, 0.13f, 0.18f, 0.95f, 10);
    text("PLACE", plx - textWidth("PLACE", 0.0058f) * 0.5f, ply - plr - 0.034f, 0.0058f,
         0.96f, 0.97f, 0.98f, 0.95f);
  }

  // ---------------- round minimap frame + label (top left) ----------------
  const hud::Layout L = hud::makeLayout(static_cast<float>(width_),
                                        static_cast<float>(height_));
  const float mmCX = (L.mapCX - width_ * 0.5f) / (height_ * 0.5f);
  const float mmCY = (height_ * 0.5f - L.mapCY) / (height_ * 0.5f);
  const float mmR = L.mapR / (height_ * 0.5f);
  // Dark rim, a bright ring and a thin inner line: a round dial, not a box.
  disc(mmCX, mmCY, mmR * 1.10f, 0.03f, 0.04f, 0.05f, 0.70f, 48);
  arc(mmCX, mmCY, mmR * 0.99f, mmR * 1.075f, 0.0f, 6.2831853f, 0.92f, 0.94f, 0.96f,
      0.90f);
  arc(mmCX, mmCY, mmR * 0.95f, mmR * 0.975f, 0.0f, 6.2831853f, 0.10f, 0.12f, 0.14f, 0.55f);
  // North marker on the rim.
  {
    const float nx = mmCX, ny = mmCY + mmR * 1.02f;
    tri(nx, ny + 0.030f, nx - 0.015f, ny - 0.004f, nx + 0.015f, ny - 0.004f, 1, 1, 1, 0.98f);
    text("N", nx - 0.0095f, ny - 0.044f, 0.0062f, 1, 1, 1, 0.95f);
  }
  // Name plate inside the bottom of the circle, so it never slides under the
  // walk stick or the steering pad.
  {
    const float lw = mmR * 1.16f;
    const float ly = mmCY - mmR * 0.78f;
    panel(mmCX - lw * 0.5f, ly, lw, 0.036f, 0.01f, 0.02f, 0.03f, 0.70f);
    text("PHNOM PENH", mmCX - lw * 0.5f + 0.010f, ly + 0.010f, 0.0052f, 0.96f, 0.96f, 0.96f,
         0.98f);
  }
  // Player arrow at the centre of the minimap.
  {
    const float cx = mmCX, cy = mmCY, mh = 0.030f;
    disc(cx, cy, mh * 1.10f, 0.03f, 0.04f, 0.05f, 0.45f, 16);
    const float px[3] = {cx, cx - mh * 0.66f, cx + mh * 0.66f};
    const float py[3] = {cy + mh, cy - mh * 0.78f, cy - mh * 0.78f};
    for (int i = 0; i < 3; i++) {
      hudVerts_.push_back(px[i]);
      hudVerts_.push_back(py[i]);
      hudVerts_.push_back(1.0f);
      hudVerts_.push_back(0.94f);
      hudVerts_.push_back(0.20f);
      hudVerts_.push_back(1.0f);
    }
  }

  // Frame-rate readout (top left).
  {
    char fb[16];
    std::snprintf(fb, sizeof(fb), "FPS %d", static_cast<int>(fps_ + 0.5f));
    text(fb, ax - 0.075f - textWidth(fb, 0.0062f), 0.665f, 0.0062f, 0.72f, 0.94f, 0.80f,
         0.92f);
  }

  // ---------------- top centre: district and nearest real place ----------
  // The khan name changes as the player drives from one area to the next, and
  // the nearest landmark tells you what is around the corner.
  {
    const double mPerLon = 111320.0 * std::cos(game.map.lat0 * 3.14159265358979 / 180.0);
    const char* zone = "PHNOM PENH";
    double bestZone = 1e30;
    for (int i = 0; i < kZoneCount; i++) {
      const ZoneDef& zd = kZones[i];
      const double zx = (zd.lon - game.map.lon0) * mPerLon;
      const double zz = (game.map.lat0 - zd.lat) * 110574.0;
      const double dd = (zx - game.px) * (zx - game.px) + (zz - game.pz) * (zz - game.pz);
      if (dd < bestZone) {
        bestZone = dd;
        zone = zd.name;
      }
    }
    const char* nearLabel = "";
    double bestNear = 1e30;
    for (int i = 0; i < kLandmarkCount; i++) {
      const LandmarkDef& d = kLandmarks[i];
      const double lx = (d.lon - game.map.lon0) * mPerLon;
      const double lz = (game.map.lat0 - d.lat) * 110574.0;
      const double dd = (lx - game.px) * (lx - game.px) + (lz - game.pz) * (lz - game.pz);
      if (dd < bestNear) {
        bestNear = dd;
        nearLabel = d.label;
      }
    }
    char nearLine[64];
    const double met = std::sqrt(bestNear);
    if (met >= 1000.0)
      std::snprintf(nearLine, sizeof(nearLine), "%s %.1f KM", nearLabel, met / 1000.0);
    else
      std::snprintf(nearLine, sizeof(nearLine), "%s %d M", nearLabel,
                    static_cast<int>(met + 0.5));
    const float pw2 = std::max(textWidth(zone, 0.0064f), textWidth(nearLine, 0.0052f)) + 0.075f;
    panel(-pw2 * 0.5f, 0.842f, pw2, 0.104f, 0.01f, 0.02f, 0.04f, 0.55f);
    text(zone, -textWidth(zone, 0.0064f) * 0.5f, 0.905f, 0.0064f, 0.98f, 0.86f, 0.46f, 0.98f);
    text(nearLine, -textWidth(nearLine, 0.0052f) * 0.5f, 0.862f, 0.0052f, 0.86f, 0.92f,
         0.98f, 0.92f);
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
  }
  {
    // Wanted stars: three lit, two dark (GTA style).
    const float sxp = ax - 0.075f - 4 * 0.062f, syp = 0.748f, srad = 0.026f;
    for (int i = 0; i < 5; i++) {
      const bool lit = i < 3;
      star(sxp + i * 0.062f, syp, srad, lit ? 1.0f : 0.16f, lit ? 0.84f : 0.17f,
           lit ? 0.16f : 0.19f, 0.96f);
    }
  }
  vitalBars();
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
  const V3 dayColor = {0.10f + 0.90f * day, 0.12f + 0.88f * day,
                       0.22f + 0.78f * day};
  const V3 fogColor = {0.07f + 0.63f * day, 0.09f + 0.69f * day,
                       0.17f + 0.71f * day};
  // ---- quality: frame rate, sun shadow map, visible chunk list -------------
  if (lastDrawTime_ > 0.0) {
    const double span = static_cast<double>(timeSeconds) - lastDrawTime_;
    if (span > 0.0001 && span < 0.5) {
      const float inst = static_cast<float>(1.0 / span);
      fps_ = fps_ <= 0.0f ? inst : lerpf(fps_, inst, 0.05f);
    }
  }
  lastDrawTime_ = timeSeconds;

  const V3 sunN = normalize(sunDir);
  const bool castShadows = shadowOk_ && sunN.y > 0.10f && night < 0.92f;
  float shadowStrength = 0.0f;
  M4 lightVp = matIdentity();
  if (castShadows) {
    shadowStrength = clampf(day * 1.5f - 0.05f, 0.0f, 1.0f);
    const float extent = 95.0f;   // metres around the player that cast shadows
    const V3 L = normalize(v3(sunN.x, std::max(sunN.y, 0.32f), sunN.z));
    const V3 centre = v3(game.px, 6.0f, game.pz);
    const M4 lview = matLookAt(centre + L * 260.0f, centre, v3(0.0f, 1.0f, 0.0f));
    const M4 lproj = matOrtho(-extent, extent, -extent, extent, 1.0f, 520.0f);
    lightVp = matMul(lproj, lview);
  }

  collectChunks(game);
  buildImportedInstances(game);
  updateExplosions(game, timeSeconds);
  buildActorInstances(game);
  const float sunI = 0.20f * day + 3.2f * std::max(sunN.y, 0.0f);
  const V3 camEye = v3(game.camX, game.camY, game.camZ);

  if (castShadows) {
    GLint prevFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glViewport(0, 0, shadowSize_, shadowSize_);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(shadowProg_);
    glUniformMatrix4fv(uShadowMvp_, 1, GL_FALSE, lightVp.m);
    drawVisibleChunks(false);
    drawActorInstances(lightVp, true, camEye, sunN, fogColor, day, night, shadowStrength,
                       lightVp, sunI);
    drawImportedShadow(lightVp);
    drawCity(lightVp, camEye, sunN, fogColor, day, night, sunI, true);
    glDisableVertexAttribArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    glViewport(0, 0, width_, height_);
  }

  glClearColor(fogColor.x, fogColor.y, fogColor.z, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  const float aspect = this->aspect();
  M4 proj = matPerspective(game.camFov, aspect, 0.4f, 1600.0f);
  const V3 eye = {game.camX, game.camY, game.camZ};
  // Free look: yaw turns the view around the player, pitch looks up and down.
  const float viewYaw = game.camYaw + game.lookYaw;
  const float cp = std::cos(game.camPitch), sp = std::sin(game.camPitch);
  const V3 at = {eye.x + std::sin(viewYaw) * cp * 10.0f, eye.y + sp * 10.0f,
                 eye.z + std::cos(viewYaw) * cp * 10.0f};
  M4 view = matLookAt(eye, at, {0, 1, 0});
  M4 vp = matMul(proj, view);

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
  glUniformMatrix4fv(uGroundMvp_, 1, GL_FALSE, vp.m);
  glUniform3f(uGroundCam_, eye.x, eye.y, eye.z);
  glUniform3f(uGroundFogColor_, fogColor.x, fogColor.y, fogColor.z);
  glUniform1f(uGroundFog_, kFogDensity);
  glUniform3f(uGroundSun_, sunN.x, sunN.y, sunN.z);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowTex_);
  glUniform1i(uGroundShadowMap_, 1);
  glUniformMatrix4fv(uGroundShadowMvp_, 1, GL_FALSE, lightVp.m);
  glUniform1f(uGroundShadowTexel_, 1.0f / static_cast<float>(shadowSize_));
  glUniform1f(uGroundShadowStrength_, shadowStrength);
  glUniform1f(uGroundNight_, night);
  glUniform3f(uGroundSky_, fogColor.x, fogColor.y, fogColor.z);
  glActiveTexture(GL_TEXTURE0);
  glBindBuffer(GL_ARRAY_BUFFER, groundVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
  glDisableVertexAttribArray(0);

  // Water.
  if (waterVerts_ > 0) {
    glUseProgram(waterProg_);
    glUniformMatrix4fv(uWaterMvp_, 1, GL_FALSE, vp.m);
    glUniform3f(uWaterCam_, eye.x, eye.y, eye.z);
    glUniform3f(uWaterFogColor_, fogColor.x, fogColor.y, fogColor.z);
    glUniform1f(uWaterFog_, kFogDensity);
    glUniform1f(uWaterTime_, timeSeconds);
    glBindBuffer(GL_ARRAY_BUFFER, waterVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glDrawArrays(GL_TRIANGLES, 0, waterVerts_);
    glDisableVertexAttribArray(0);
  }

  // Roads, buildings and cars share the textured program.
  glUseProgram(texProg_);
  glUniformMatrix4fv(uTexMvp_, 1, GL_FALSE, vp.m);
  glUniform3f(uTexCam_, eye.x, eye.y, eye.z);
  {
    // PBR-lite: ពន្លឺតាម normal ពិត + specular តាម "roughness" (លៃតម្រូវតាមម៉ោង)
    const float sl = std::sqrt(sunDir.x * sunDir.x + sunDir.y * sunDir.y +
                               sunDir.z * sunDir.z);
    const float inv = sl > 1e-4f ? 1.0f / sl : 0.0f;
    glUniform3f(glGetUniformLocation(texProg_, "uSunDir"), sunDir.x * inv,
                sunDir.y * inv, sunDir.z * inv);
    glUniform1f(glGetUniformLocation(texProg_, "uBump"), 0.9f);
    glUniform1f(glGetUniformLocation(texProg_, "uShine"), night > 0.6f ? 46.0f : 24.0f);
    glUniform1f(glGetUniformLocation(texProg_, "uSpecK"), night > 0.6f ? 0.05f : 0.11f);
  }
  glUniform3f(uTexFogColor_, fogColor.x, fogColor.y, fogColor.z);
  glUniform1f(uTexFog_, kFogDensity);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(uTexTex_, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowTex_);
  glUniform1i(uTexShadowMap_, 1);
  glUniformMatrix4fv(uTexShadowMvp_, 1, GL_FALSE, lightVp.m);
  glUniform1f(uTexShadowTexel_, 1.0f / static_cast<float>(shadowSize_));
  glUniform1f(uTexShadowStrength_, shadowStrength);
  glActiveTexture(GL_TEXTURE0);
  glUniform3f(uTexDay_, dayColor.x, dayColor.y, dayColor.z);
  glUniform1f(uTexNight_, night);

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
  drawVisibleChunks(true);

  glUniform1f(uTexNight_, 0.0f);   // only facades glow at night

  // Street trees: camera-facing billboards.
  buildTreeVertices(game);
  if (!treeVerts_.empty()) {
    glBindTexture(GL_TEXTURE_2D, treeTex_);
    glUniform1f(uTexAlpha_, 0.32f);
    glBindBuffer(GL_ARRAY_BUFFER, treeVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(treeVerts_.size() * sizeof(float)),
                 treeVerts_.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(treeVerts_.size() / 8));
    glUniform1f(uTexAlpha_, 0.0f);
  }

  // Palms on the avenues, same billboard path with their own sprite.
  if (!palmVerts_.empty()) {
    glBindTexture(GL_TEXTURE_2D, palmTex_);
    glUniform1f(uTexAlpha_, 0.32f);
    glBindBuffer(GL_ARRAY_BUFFER, treeVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(palmVerts_.size() * sizeof(float)),
                 palmVerts_.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(palmVerts_.size() / 8));
    glUniform1f(uTexAlpha_, 0.0f);
  }

  // Street lights at night: additive pools on the road and glowing heads.
  buildLampVertices(game);
  if (!postVerts_.empty()) {
    glBindBuffer(GL_ARRAY_BUFFER, treeVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(postVerts_.size() * sizeof(float)),
                 postVerts_.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(postVerts_.size() / 8));
    glDisableVertexAttribArray(2);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(0);
  }

  if (!lampVerts_.empty()) {
    glUseProgram(glowProg_);
    glUniformMatrix4fv(uGlowMvp_, 1, GL_FALSE, vp.m);
    glUniform3f(uGlowCam_, eye.x, eye.y, eye.z);
    glUniform1f(uGlowFog_, kFogDensity);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glBindBuffer(GL_ARRAY_BUFFER, glowVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(lampVerts_.size() * sizeof(float)),
                 lampVerts_.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, reinterpret_cast<void*>(12));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 36, reinterpret_cast<void*>(20));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(lampVerts_.size() / 9));
    glDisableVertexAttribArray(3);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }

  // Contact shadows under the cars, blended and without depth writes.
  buildShadowVertices(game);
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

  glDisableVertexAttribArray(0);
  glDisableVertexAttribArray(1);
  glDisableVertexAttribArray(2);

  // 3D actors: 100 vehicle variants, 100 people, the airliners, all PBR.
  drawActorInstances(vp, false, eye, sunN, fogColor, day, night, shadowStrength, lightVp,
                     sunI);

  // Imported mint.gg cars (CC0) for the player and nearby traffic.
  drawImported(vp, eye, sunN, fogColor, day, night, sunI);

  // Real buildings from the downloaded CC0 meshes, instanced.
  drawCity(vp, eye, sunN, fogColor, day, night, sunI, false);

  // Explosions: fire + smoke billboards.
  drawExplosions(vp, eye, timeSeconds);

  // Minimap content, or the whole city when the map is open.
  const hud::Layout L = hud::makeLayout(static_cast<float>(width_),
                                        static_cast<float>(height_));
  if (hud.title) {
    // Title screen on top: no minimap or buttons behind it.
  } else if (hud.fullMap) {
    drawFullMap(game);
  } else if (minimapVerts_ > 0) {
    const int mmPixels = static_cast<int>(L.mapR * 2.0f);
    const int mmLeft = static_cast<int>(L.mapCX - L.mapR);
    const int mmBottom = static_cast<int>(height_ - (L.mapCY + L.mapR));
    glEnable(GL_SCISSOR_TEST);
    glScissor(mmLeft, mmBottom, mmPixels, mmPixels);
    glViewport(mmLeft, mmBottom, mmPixels, mmPixels);
    glDisable(GL_DEPTH_TEST);   // the map overlay is always on top
    glUseProgram(hudProg_);
    // The round mask: everything outside the circle is thrown away.
    glUniform4f(uHudClip_, L.mapCX, height_ - L.mapCY, L.mapR - 1.0f, 1.0f);
    const M4 identity = matIdentity();
    glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, identity.m);
    // Dark disc behind the roads, so the map is readable day and night.
    {
      const float bg[36] = {-1, -1, 0.10f, 0.13f, 0.12f, 1,  1, -1, 0.10f, 0.13f, 0.12f, 1,
                            1, 1, 0.10f, 0.13f, 0.12f, 1,     -1, -1, 0.10f, 0.13f, 0.12f, 1,
                            1, 1, 0.10f, 0.13f, 0.12f, 1,     -1, 1, 0.10f, 0.13f, 0.12f, 1};
      glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
      glBufferData(GL_ARRAY_BUFFER, sizeof(bg), bg, GL_DYNAMIC_DRAW);
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
      glEnableVertexAttribArray(3);
      glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
      glDrawArrays(GL_TRIANGLES, 0, 6);
      glDisableVertexAttribArray(3);
      glDisableVertexAttribArray(0);
    }
    // World +Z is south, so flip the vertical axis to keep north pointing up.
    const float r = hud.minimapRange;
    M4 mm = matOrtho(game.px - r, game.px + r, game.pz + r, game.pz - r, -100.0f,
                     100.0f);
    glUniformMatrix4fv(uHudMvp_, 1, GL_FALSE, mm.m);
    glBindBuffer(GL_ARRAY_BUFFER, minimapVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 24, nullptr);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void*>(8));
    glDrawArrays(GL_TRIANGLES, 0, minimapVerts_);
    glDisableVertexAttribArray(3);
    glDisableVertexAttribArray(0);
    glUniform4f(uHudClip_, 0.0f, 0.0f, 0.0f, 0.0f);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glViewport(0, 0, width_, height_);
  }

  // HUD.
  buildHud(game, hud);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(hudProg_);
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
