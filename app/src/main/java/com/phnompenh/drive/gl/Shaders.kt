package com.phnompenh.drive.gl

import android.opengl.GLES30
import android.util.Log

internal object Shaders {
    private const val TAG = "PPDriveShaders"

    const val TEX_VS = """#version 300 es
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
}"""

    const val TEX_FS = """#version 300 es
precision highp float;
in vec2 vUV; in vec3 vTint; in vec3 vWorld; in vec4 vShadowCoord;
uniform sampler2D uTex;
uniform sampler2D uShadowTex;
uniform sampler2D uAsphaltTex;
uniform sampler2D uAsphaltNorm;
uniform sampler2D uSurfTex;
uniform vec3 uCam; uniform vec3 uFogColor; uniform float uFog;
uniform float uAlphaTest;
uniform vec3 uDayColor;
uniform float uNight;
out vec4 o;
float sampleTexShadow(vec4 sc) {
  vec3 proj = sc.xyz / sc.w;
  proj = proj * 0.5 + 0.5;
  if (proj.x < 0.01 || proj.x > 0.99 || proj.y < 0.01 || proj.y > 0.99 || proj.z > 1.0)
    return 1.0;
  float texel = 1.0 / 1024.0;
  float sh = 0.0;
  for (int x = 0; x <= 1; x++) {
    for (int y = 0; y <= 1; y++) {
      vec2 off = (vec2(float(x), float(y)) - 0.5) * texel;
      float d = texture(uShadowTex, proj.xy + off).r;
      sh += (proj.z - 0.00065 <= d) ? 1.0 : 0.0;
    }
  }
  return mix(0.36, 1.0, sh * 0.25);
}
void main() {
  vec3 c;
  float flatAlpha = 1.0;
  float winMask = 0.0;
  float wallRough = 0.72;
  bool isRoadSurface = false;
  if (vUV.x < 0.0) {
    c = vTint;
    flatAlpha = clamp(-vUV.y, 0.0, 1.0);
    if (flatAlpha > 0.98 && vWorld.y < 0.25) {
      isRoadSurface = true;
      vec3 asp = texture(uAsphaltTex, vWorld.xz * 0.16).rgb;
      c = mix(c, c * (asp * 3.2), 0.72);
    }
  } else {
    vec4 t = texture(uTex, vUV);
    if (t.a < uAlphaTest) discard;
    vec3 wallCol = t.rgb * vTint;
    vec3 glassCol = t.rgb * mix(vec3(1.0), vTint, 0.18);
    winMask = t.a;
    c = mix(wallCol, glassCol, smoothstep(0.20, 0.72, winMask));
  }

  vec3 dpdx = dFdx(vWorld);
  vec3 dpdy = dFdy(vWorld);
  vec3 N = cross(dpdx, dpdy);
  float nLen = length(N);
  N = (nLen > 1e-6) ? (N / nLen) : vec3(0.0, 1.0, 0.0);
  if (N.y < 0.0 && vWorld.y < 0.3) N = -N;
  vec3 L = normalize(vec3(0.44, 0.62, 0.35));
  vec3 V = normalize(uCam - vWorld);

  if (!isRoadSurface && vUV.x >= 0.0) {
    vec2 detailCoord = (abs(N.y) > 0.60) ? vWorld.xz * 0.22 : vec2(vWorld.x + vWorld.z, vWorld.y) * 0.24;
    vec3 surf = texture(uSurfTex, detailCoord + vUV * 1.5).rgb;
    wallRough = mix(0.42, 0.86, surf.r) * (1.0 - winMask * 0.70);
    c *= mix(0.90, 1.06, surf.g);
  }

  if (isRoadSurface) {
    vec4 nm = texture(uAsphaltNorm, vWorld.xz * 0.16);
    vec3 aspN = normalize(vec3((nm.x * 2.0 - 1.0) * 0.38, 1.0, (nm.y * 2.0 - 1.0) * 0.38));
    N = normalize(mix(N, aspN, 0.75));
    wallRough = clamp(nm.a, 0.22, 0.92);
  } else if (vUV.x >= 0.0) {
    vec3 wNm = texture(uAsphaltNorm, vec2(vWorld.x + vWorld.z, vWorld.y) * 0.32).xyz * 2.0 - 1.0;
    N = normalize(N + vec3(wNm.x * 0.12, wNm.y * 0.08, wNm.x * 0.12) * wallRough);
  }

  float NdotL = max(dot(N, L), 0.0);
  float sh = mix(1.0, sampleTexShadow(vShadowCoord), 1.0 - uNight * 0.85);

  vec3 skyAmb = mix(vec3(0.32, 0.40, 0.54), vec3(0.06, 0.08, 0.14), uNight);
  vec3 sunLight = uDayColor * (0.46 + 0.88 * NdotL) * sh;
  float baseAO = (vUV.x >= 0.0) ? mix(0.78, 1.0, smoothstep(0.0, 2.0, vWorld.y)) : 1.0;
  c = c * (sunLight + skyAmb * 0.34) * baseAO;

  vec3 H = normalize(V + L);
  if (isRoadSurface) {
    float spec = pow(max(dot(N, H), 0.0), mix(16.0, 48.0, 1.0 - wallRough)) * (1.0 - uNight) * sh;
    c += uDayColor * spec * 0.20;
  } else if (winMask > 0.20) {
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.6);
    float winSpec = pow(max(dot(N, H), 0.0), 64.0) * sh;
    vec3 skyRefl = mix(vec3(0.56, 0.76, 0.96), vec3(0.10, 0.14, 0.24), uNight);
    c += (skyRefl * fresnel * 0.46 + uDayColor * winSpec * 0.36) * winMask;
  }

  float lampGrid = smoothstep(0.65, 1.0, sin(vWorld.x * 0.22) * sin(vWorld.z * 0.22));
  c += vec3(0.95, 0.72, 0.36) * lampGrid * uNight * 0.16 * (1.0 - step(2.5, vWorld.y));
  float roomSeed = fract(sin(dot(floor(vec2((vWorld.x + vWorld.z) * 0.32, vWorld.y * 0.30)), vec2(12.9898, 78.233))) * 43758.5453);
  float litWeight = (vWorld.y < 3.6) ? step(0.22, roomSeed) : step(0.44, roomSeed);
  vec3 roomGlow = mix(vec3(1.0, 0.78, 0.44), vec3(0.82, 0.90, 1.0), step(0.80, roomSeed));
  c += roomGlow * winMask * litWeight * uNight * 0.82;
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  c = mix(c, uFogColor, clamp(fog, 0.0, 1.0));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  o = vec4(pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)), flatAlpha);
}"""

    const val GROUND_VS = """#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
out vec3 vWorld;
void main() {
  vWorld = aPos;
  gl_Position = uMVP * vec4(aPos, 1.0);
}"""

    const val GROUND_FS = """#version 300 es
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
  vec2 g = abs(fract(p / 3.0) - 0.5);
  col *= 0.93 + 0.07 * step(0.45, max(g.x, g.y));
  col *= 0.88 + 0.22 * n;
  float d = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(d * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
}"""

    const val WATER_VS = """#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
out vec3 vWorld;
void main() {
  vWorld = aPos;
  gl_Position = uMVP * vec4(aPos, 1.0);
}"""

    const val WATER_FS = """#version 300 es
precision highp float;
in vec3 vWorld;
uniform vec3 uCam; uniform vec3 uFogColor; uniform float uFog; uniform float uTime;
uniform vec4 uPlayer;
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
  for (int i = 0; i < 2; i++) { v += a * wNoise(p); p *= 2.03; a *= 0.5; }
  return v;
}

vec3 wave(vec2 p, vec2 dir, float f, float h, float sp) {
  vec2 d = normalize(dir);
  float ph = dot(p, d) * f + uTime * sp;
  return vec3(d * (cos(ph) * f * h), sin(ph) * h);
}

void main() {
  vec2 p = vWorld.xz;
  float dist = length(uCam - vWorld);

  vec3 w = wave(p, vec2( 0.92,  0.38), 0.28, 0.14, 1.10)
         + wave(p, vec2(-0.45,  0.89), 0.56, 0.075, 1.45)
         + wave(p, vec2( 0.72, -0.69), 1.15, 0.036, 1.95)
         + wave(p, vec2(-0.88, -0.47), 2.10, 0.018, 2.55);

  float microFade = exp(-dist * 0.014);
  vec2 microN = vec2(
    wFbm(p * 1.15 + vec2(uTime * 0.35, -uTime * 0.22)) - 0.5,
    wFbm(p * 1.25 + vec2(-uTime * 0.28, uTime * 0.31) + 7.3) - 0.5
  ) * 0.28 * microFade;

  vec2 g = w.xy + microN;

  vec2 dp = p - uPlayer.xy;
  float rDist = length(dp);
  float foam = 0.0;
  if (rDist < 28.0 && (uPlayer.w > 0.5 || rDist < 12.0)) {
    float spd = clamp(abs(uPlayer.z) * 0.18 + uPlayer.w * 0.65, 0.15, 1.8);
    float ringEnv = exp(-rDist * 0.16) * spd;
    float ringWave = sin(rDist * 2.8 - uTime * 7.5);
    vec2 rDir = (rDist > 0.05) ? (dp / rDist) : vec2(0.0, 1.0);
    g += rDir * ringWave * 0.34 * ringEnv;
    float froth = wNoise(p * 2.4 + vec2(uTime * 0.9, -uTime * 0.7));
    foam += smoothstep(0.35, 0.85, (1.0 - smoothstep(0.5, 5.5 + spd * 2.5, rDist)) + froth * 0.35) * clamp(spd, 0.3, 1.0);
  }

  float crestNoise = wNoise(p * 0.85 - vec2(uTime * 0.25, uTime * 0.18));
  foam += smoothstep(0.14, 0.24, w.z) * smoothstep(0.48, 0.78, crestNoise) * 0.38;
  foam = clamp(foam, 0.0, 0.95);

  vec3 N = normalize(vec3(-g.x, 1.0, -g.y));
  vec3 V = normalize(uCam - vWorld);
  vec3 R = reflect(-V, N);
  R.y = max(R.y, 0.02);

  float NdotV = max(dot(N, V), 0.0);
  float F = 0.03 + 0.97 * pow(1.0 - NdotV, 5.0);
  float day = clamp(dot(uFogColor, vec3(0.333)) * 1.65, 0.08, 1.0);

  vec3 skyGrad = mix(uFogColor, vec3(0.14, 0.36, 0.68) * day, clamp(R.y * 1.5, 0.0, 1.0));
  vec2 cloudUV = R.xz / (R.y + 0.18) * 0.45 + vec2(uTime * 0.012, uTime * 0.006);
  float clouds = smoothstep(0.48, 0.80, wFbm(cloudUV));
  vec3 skyRefl = mix(skyGrad, vec3(0.95, 0.97, 1.0) * day, clouds * 0.55 * (1.0 - R.y * 0.4));

  vec3 L = normalize(vec3(0.44, 0.62, 0.35));
  float sss = pow(max(dot(V, -L + N * 0.45), 0.0), 3.0) * clamp(w.z * 3.5 + 0.4, 0.0, 1.0);
  vec3 deepWater = vec3(0.03, 0.14, 0.18) * day;
  vec3 shallowScatter = vec3(0.07, 0.34, 0.32) * day;
  vec3 body = mix(deepWater, shallowScatter, clamp(sss * 0.75 + 0.22, 0.0, 1.0));

  vec3 col = mix(body, skyRefl, F);

  vec3 H = normalize(V + L);
  float specBroad = pow(max(dot(N, H), 0.0), 96.0) * 0.65;
  float specGlint = pow(max(dot(R, L), 0.0), 420.0) * 4.2;
  col += vec3(1.0, 0.94, 0.78) * (specBroad + specGlint) * day;

  vec3 foamCol = vec3(0.90, 0.95, 0.98) * day;
  col = mix(col, foamCol, foam);

  float fog = 1.0 - exp(-pow(dist * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  float alpha = mix(0.84, 0.98, clamp(F + foam, 0.0, 1.0));
  o = vec4(pow(max(col, vec3(0.0)), vec3(1.0 / 2.2)), alpha);
}"""

    const val HUD_VS = """#version 300 es
precision highp float;
in vec2 aPos; in vec4 aCol;
uniform mat4 uMVP;
out vec4 vCol;
out vec2 vNdc;
void main() {
  vCol = aCol;
  gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
  vNdc = gl_Position.xy / gl_Position.w;
}"""

    const val HUD_FS = """#version 300 es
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
}"""

    const val SKY_VS = """#version 300 es
in vec2 aPos; out vec2 vUV;
void main() { vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.9999, 1.0); }"""

    const val SKY_FS = """#version 300 es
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

  vec2 cp = vec2((vUV.x - 0.5) * uAspect, vUV.y * 1.9) * vec2(2.6, 3.4);
  float base = fbm(cp * 0.62 + vec2(4.3, 1.7));
  float detail = fbm(cp * 1.9 + vec2(9.1, 3.3));
  float cl = smoothstep(0.46, 0.74, base * 0.78 + detail * 0.30);
  cl *= smoothstep(0.05, 0.32, vUV.y);
  float bright = 0.70 + 0.30 * smoothstep(0.45, 0.90, detail);
  vec3 cloudCol = mix(vec3(0.62, 0.67, 0.76), vec3(1.0, 0.99, 0.96), bright);
  cloudCol = mix(cloudCol, vec3(0.10, 0.12, 0.20), uNight * 0.85);
  col = mix(col, cloudCol, cl * 0.94);

  float star = step(0.9982, hash(floor(vUV * vec2(720.0, 460.0))));
  star *= uNight * smoothstep(0.10, 0.42, vUV.y);
  col += vec3(star) * 0.9;

  vec2 d = vec2((vUV.x - 0.5) * uAspect, vUV.y - 0.30);
  float r = length(d);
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
}"""

    const val SHADOW_VS = """#version 300 es
in vec3 aPos;
uniform mat4 uMVP;
void main() {
  gl_Position = uMVP * vec4(aPos, 1.0);
}"""

    const val SHADOW_FS = """#version 300 es
precision mediump float;
out vec4 o;
void main() { o = vec4(1.0); }"""

    const val PBR_VS = """#version 300 es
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
}"""

    const val PBR_FS = """#version 300 es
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
  float bias = max(0.0008 * (1.0 - NdotL), 0.00024);
  float texel = 1.0 / 1024.0;
  float sh = 0.0;
  for (int x = 0; x <= 1; x++) {
    for (int y = 0; y <= 1; y++) {
      vec2 off = (vec2(float(x), float(y)) - 0.5) * texel;
      float d = texture(uShadowTex, proj.xy + off).r;
      sh += (proj.z - bias <= d) ? 1.0 : 0.0;
    }
  }
  return mix(0.32, 1.0, sh * 0.25);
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
    float stLum = dot(st, vec3(0.299, 0.587, 0.114));
    float texWeight = step(0.22, rough) * (1.0 - step(0.60, metal));
    albedo *= mix(1.0, clamp(stLum * 1.40, 0.62, 1.24), 0.52 * texWeight);
    if (abs(N.y) < 0.55 && vWorld.y > 0.5) {
      if (rough < 0.20 && metal < 0.70) {
        // Glass skyscraper curtain-wall mullions + floor-by-floor spandrels & night office glow
        float fy = fract(vWorld.y / 3.6);
        float fx = fract((vWorld.x * abs(N.z) + vWorld.z * abs(N.x) + vWorld.x * 0.35 + vWorld.z * 0.35) / 2.2);
        float spandrel = 1.0 - smoothstep(0.14, 0.18, fy);
        float mullion = 1.0 - smoothstep(0.08, 0.12, min(fx, 1.0 - fx));
        float frameMask = max(spandrel, mullion);
        float cellSeed = fract(sin(dot(floor(vec2((vWorld.x + vWorld.z) / 2.2, vWorld.y / 3.6)), vec2(12.9898, 78.233))) * 43758.5453);
        vec3 paneCol = mix(albedo * vec3(0.86, 0.96, 1.12), vec3(0.22, 0.42, 0.64), 0.35) * (0.86 + 0.24 * cellSeed);
        vec3 frameCol = vec3(0.08, 0.10, 0.13);
        albedo = mix(paneCol, frameCol, frameMask);
        rough = mix(rough, 0.46, frameMask);
        metal = mix(metal, 0.62, frameMask);
        emissive = max(emissive, (1.0 - frameMask) * step(0.45, cellSeed) * uNight * 0.78);
      } else if (rough > 0.62 && metal < 0.15) {
        // Architectural stone/concrete facade courses on landmark podiums
        float fy = fract(vWorld.y / 3.8);
        float fx = fract((vWorld.x + vWorld.z) / 4.2);
        float joint = max(1.0 - smoothstep(0.03, 0.06, fy), 1.0 - smoothstep(0.03, 0.06, fx));
        albedo *= (1.0 - joint * 0.16);
      }
    }
  } else if (uAlbedoMode > 2.5) {
    vec3 texCol = texture(uAlbedoTex, vUV).rgb * vColor;
    if (uUsePaint > 1.5) {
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
  if (uUsePaint > 0.5 && uUsePaint < 1.5 && metal > 0.10 && metal < 0.46 && rough < 0.22) {
    albedo = uPaint;
  }
  vec3 F0 = mix(vec3(0.04), albedo, metal);
  vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
  float D = D_GGX(NdotH, rough);
  float G = G_Schlick(NdotV, rough) * G_Schlick(NdotL, rough);
  vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
  vec3 kD = (vec3(1.0) - F) * (1.0 - metal);

  float shadow = mix(1.0, sampleShadow(vShadowCoord, NdotL), 1.0 - uNight * 0.85);
  vec3 sunRad = uDayColor * 2.5;
  vec3 Lo = (kD * albedo / PI + spec) * sunRad * NdotL * shadow;

  vec3 R = reflect(-V, N);
  vec3 skyCol = mix(vec3(0.28, 0.48, 0.78), vec3(0.05, 0.07, 0.14), uNight);
  vec3 horCol = mix(vec3(0.72, 0.80, 0.90), vec3(0.10, 0.13, 0.22), uNight);
  vec3 gndCol = vec3(0.16, 0.15, 0.14) * uDayColor;
  float horBand = exp(-abs(R.y) * 5.2);
  float cloudRefl = smoothstep(0.12, 0.65, R.y) * (0.5 + 0.5 * sin(R.x * 5.0 + R.z * 3.5));
  vec3 env = mix(gndCol, skyCol, smoothstep(-0.12, 0.60, R.y));
  env = mix(env, horCol, clamp(horBand * 0.62 + cloudRefl * 0.20 * (1.0 - uNight), 0.0, 1.0));
  env += uDayColor * pow(max(dot(R, L), 0.0), 84.0) * (1.0 - rough) * 1.15 * shadow;
  bool isCarPaint = (metal > 0.10 && metal < 0.48 && rough < 0.25);
  float clearcoat = isCarPaint ? (0.04 + 0.42 * pow(1.0 - NdotV, 5.0)) : 0.0;
  float coatSpec = isCarPaint ? (D_GGX(NdotH, 0.06) * 0.22 * NdotL * shadow) : 0.0;
  float wallContact = (abs(N.y) < 0.45 && vWorld.y > 0.02) ? mix(0.68, 1.0, smoothstep(0.0, 1.8, vWorld.y)) : 1.0;
  float aoFinal = ao * wallContact;
  vec3 amb = (kD * albedo * mix(gndCol, skyCol, clamp(N.y * 0.5 + 0.5, 0.0, 1.0)) * 0.76
              + env * (F * (1.0 - rough * 0.78) + vec3(clearcoat * 0.58))) * aoFinal + uDayColor * coatSpec;

  vec3 col = amb + Lo * 1.08 + albedo * emissive * (0.35 + 0.85 * uNight);

  float dist = length(uCam - vWorld);
  float fog = 1.0 - exp(-pow(dist * uFog, 2.0));
  col = mix(col, uFogColor, clamp(fog, 0.0, 1.0));
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  o = vec4(pow(max(col, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}"""

    private fun compileShader(type: Int, src: String): Int {
        val shader = GLES30.glCreateShader(type)
        GLES30.glShaderSource(shader, src)
        GLES30.glCompileShader(shader)
        val status = IntArray(1)
        GLES30.glGetShaderiv(shader, GLES30.GL_COMPILE_STATUS, status, 0)
        if (status[0] == 0) {
            val log = GLES30.glGetShaderInfoLog(shader)
            Log.e(TAG, "Shader compile error: $log")
            GLES30.glDeleteShader(shader)
            return 0
        }
        return shader
    }

    fun linkStandardProgram(vs: String, fs: String): Int {
        val v = compileShader(GLES30.GL_VERTEX_SHADER, vs)
        val f = compileShader(GLES30.GL_FRAGMENT_SHADER, fs)
        if (v == 0 || f == 0) {
            if (v != 0) GLES30.glDeleteShader(v)
            if (f != 0) GLES30.glDeleteShader(f)
            return 0
        }
        val prog = GLES30.glCreateProgram()
        GLES30.glAttachShader(prog, v)
        GLES30.glAttachShader(prog, f)
        GLES30.glBindAttribLocation(prog, 0, "aPos")
        GLES30.glBindAttribLocation(prog, 1, "aUV")
        GLES30.glBindAttribLocation(prog, 2, "aTint")
        GLES30.glBindAttribLocation(prog, 3, "aCol")
        GLES30.glLinkProgram(prog)
        val status = IntArray(1)
        GLES30.glGetProgramiv(prog, GLES30.GL_LINK_STATUS, status, 0)
        GLES30.glDeleteShader(v)
        GLES30.glDeleteShader(f)
        if (status[0] == 0) {
            Log.e(TAG, "Program link error: ${GLES30.glGetProgramInfoLog(prog)}")
            GLES30.glDeleteProgram(prog)
            return 0
        }
        return prog
    }

    fun linkPbrProgram(): Int {
        val v = compileShader(GLES30.GL_VERTEX_SHADER, PBR_VS)
        val f = compileShader(GLES30.GL_FRAGMENT_SHADER, PBR_FS)
        if (v == 0 || f == 0) {
            if (v != 0) GLES30.glDeleteShader(v)
            if (f != 0) GLES30.glDeleteShader(f)
            return 0
        }
        val prog = GLES30.glCreateProgram()
        GLES30.glAttachShader(prog, v)
        GLES30.glAttachShader(prog, f)
        GLES30.glBindAttribLocation(prog, 0, "aPos")
        GLES30.glBindAttribLocation(prog, 1, "aNormal")
        GLES30.glBindAttribLocation(prog, 2, "aUV")
        GLES30.glBindAttribLocation(prog, 3, "aColor")
        GLES30.glBindAttribLocation(prog, 4, "aPbr")
        GLES30.glLinkProgram(prog)
        val status = IntArray(1)
        GLES30.glGetProgramiv(prog, GLES30.GL_LINK_STATUS, status, 0)
        GLES30.glDeleteShader(v)
        GLES30.glDeleteShader(f)
        if (status[0] == 0) {
            Log.e(TAG, "PBR link error: ${GLES30.glGetProgramInfoLog(prog)}")
            GLES30.glDeleteProgram(prog)
            return 0
        }
        return prog
    }
}
