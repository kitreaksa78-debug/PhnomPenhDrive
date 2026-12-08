#include "mesh_vehicles.h"

#include <algorithm>
#include <cmath>

namespace pp {
namespace {

// Helper to build a 3D steering wheel at (cx, cy, cz) tilted toward driver.
void addSteeringWheel(MeshBuilder& mb, V3 center, float radius, int lod) {
  if (lod >= LOD2) return;
  M4 tilt = matMul(matTranslate(center), matRotX(-0.52f));
  mb.setMaterial(mat::darkTrim());
  // Steering column
  mb.addCylinder(v3(0, 0, 0), radius * 0.14f, radius * 0.12f, 0.28f,
                 lod == LOD0 ? 8 : 6, true, true, &tilt);
  // Rim ring approximated with segmented boxes for clean mobile triangle count
  int segs = (lod == LOD0) ? 10 : 6;
  for (int i = 0; i < segs; i++) {
    float a = (static_cast<float>(i) / segs) * 6.2831853f;
    M4 segXform = matMul(tilt, matRotY(a));
    mb.addBox(v3(0, 0.28f, radius), v3(radius * 0.65f, 0.032f, 0.032f), &segXform);
  }
  // Center hub + spokes
  mb.addBox(v3(0, 0.28f, 0), v3(radius * 1.8f, 0.025f, 0.04f), &tilt);
}

// Helper to build a car/truck seat.
void addSeat(MeshBuilder& mb, V3 base, float width, int lod) {
  if (lod >= LOD2) return;
  mb.setMaterial(mat::interiorSeat());
  mb.addBeveledBox(base + v3(0, 0.08f, 0), v3(width, 0.14f, 0.46f), 0.025f);
  M4 backRot = matMul(matTranslate(base + v3(0, 0.34f, -0.18f)), matRotX(-0.18f));
  mb.addBeveledBox(v3(0, 0, 0), v3(width * 0.94f, 0.52f, 0.12f), 0.025f, &backRot);
  if (lod == LOD0) {
    mb.addBeveledBox(base + v3(0, 0.66f, -0.23f), v3(width * 0.50f, 0.16f, 0.09f), 0.02f);
  }
}

void buildFourWheelCarBody(MeshData& out, int lod, V3 paintColor, float len, float wid,
                           float bodyH, float cabinH, float hoodLen, float trunkLen,
                           bool isSuv, bool isPickup) {
  MeshBuilder mb(out);
  float hw = wid * 0.5f;
  float hl = len * 0.5f;
  float groundClear = isSuv ? 0.26f : 0.20f;

  if (lod == LOD3) {
    mb.setMaterial(mat::carPaint(paintColor));
    mb.addBox(v3(0, groundClear + bodyH * 0.5f, 0), v3(wid, bodyH, len));
    float cabLen = len - hoodLen - trunkLen;
    float cabZ = -hl + trunkLen + cabLen * 0.5f;
    mb.setMaterial(mat::glass());
    mb.addBox(v3(0, groundClear + bodyH + cabinH * 0.5f, cabZ),
              v3(wid * 0.86f, cabinH, cabLen));
    return;
  }

  float bev = (lod == LOD0) ? 0.055f : 0.03f;
  float wheelFrontZ = isPickup ? 1.68f : (isSuv ? 1.48f : 1.42f);
  float wheelRearZ  = isPickup ? -1.58f : (isSuv ? -1.46f : -1.40f);
  float archR = isPickup ? 0.48f : (isSuv ? 0.45f : 0.40f);

  // Dark inner chassis & wheel-well liners (prevents body from clipping wheels)
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, groundClear + 0.08f, 0), v3(wid * 0.68f, 0.16f, len * 0.92f));
  // Side rocker sills between front and rear wheel arches
  float midLen = (wheelFrontZ - archR) - (wheelRearZ + archR);
  float midZ = (wheelFrontZ - archR + wheelRearZ + archR) * 0.5f;
  if (midLen > 0.4f) {
    mb.addBeveledBox(v3(0, groundClear + 0.08f, midZ), v3(wid * 0.98f, 0.16f, midLen), 0.02f);
  }

  // Front & rear sculpted bumpers with lower air dam
  mb.addBeveledBox(v3(0, groundClear + 0.15f, hl - 0.07f), v3(wid * 0.98f, 0.24f, 0.20f), bev);
  mb.addBeveledBox(v3(0, groundClear + 0.16f, -hl + 0.07f), v3(wid * 0.98f, 0.24f, 0.20f), bev);

  // Main body shell split around wheel wells for realistic wheel-arch cutouts
  mb.setMaterial(mat::carPaint(paintColor));
  if (isPickup) {
    float bedLen = len * 0.38f;
    float cabBodyLen = len - bedLen - 0.08f;
    float cabBodyZ = hl - cabBodyLen * 0.5f;
    float bedZ = -hl + bedLen * 0.5f;
    mb.addBeveledBox(v3(0, groundClear + bodyH * 0.52f, cabBodyZ),
                     v3(wid * 0.96f, bodyH * 0.96f, cabBodyLen), bev);
    mb.addBox(v3(0, groundClear + 0.16f, bedZ), v3(wid * 0.96f, 0.14f, bedLen));
    mb.addBeveledBox(v3(-hw + 0.07f, groundClear + bodyH * 0.54f, bedZ),
                     v3(0.14f, bodyH * 0.85f, bedLen), bev * 0.6f);
    mb.addBeveledBox(v3(hw - 0.07f, groundClear + bodyH * 0.54f, bedZ),
                     v3(0.14f, bodyH * 0.85f, bedLen), bev * 0.6f);
    mb.addBeveledBox(v3(0, groundClear + bodyH * 0.54f, -hl + 0.07f),
                     v3(wid * 0.96f, bodyH * 0.85f, 0.14f), bev * 0.6f);
  } else {
    // Upper body beltline (above wheel arches)
    float beltY = groundClear + bodyH * 0.68f;
    float beltH = bodyH * 0.64f;
    mb.addBeveledBox(v3(0, beltY, 0), v3(wid, beltH, len * 0.96f), bev);
    // Center lower door body between front & rear wheel wells
    if (midLen > 0.4f) {
      mb.addBeveledBox(v3(0, groundClear + bodyH * 0.32f, midZ),
                       v3(wid, bodyH * 0.44f, midLen), bev * 0.6f);
    }
    // Front nose & rear quarter lower body
    float noseLen = (hl - 0.06f) - (wheelFrontZ + archR);
    if (noseLen > 0.12f) {
      mb.addBeveledBox(v3(0, groundClear + bodyH * 0.32f, wheelFrontZ + archR + noseLen * 0.5f),
                       v3(wid * 0.96f, bodyH * 0.42f, noseLen), bev * 0.5f);
    }
    float tailLen = (wheelRearZ - archR) - (-hl + 0.06f);
    if (tailLen > 0.12f) {
      mb.addBeveledBox(v3(0, groundClear + bodyH * 0.32f, -hl + 0.06f + tailLen * 0.5f),
                       v3(wid * 0.96f, bodyH * 0.42f, tailLen), bev * 0.5f);
    }
    // Flared wheel-arch eyebrows
    if (lod <= LOD1) {
      for (float wz : {wheelFrontZ, wheelRearZ}) {
        for (float sx : {-1.0f, 1.0f}) {
          mb.addBeveledBox(v3(sx * (hw - 0.04f), groundClear + bodyH * 0.56f, wz),
                           v3(0.11f, 0.09f, archR * 1.9f), 0.02f);
        }
      }
    }
  }

  // Sloped hood tapering toward front grille
  mb.setMaterial(mat::carPaint(paintColor));
  M4 hoodRot = matMul(matTranslate(v3(0, groundClear + bodyH - 0.01f, hl - hoodLen * 0.5f - 0.04f)),
                      matRotX(0.06f));
  mb.addBeveledBox(v3(0, 0, 0), v3(wid * 0.90f, 0.10f, hoodLen * 0.92f), bev * 0.5f, &hoodRot);

  // Chrome & dark-mesh front grille
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, groundClear + bodyH * 0.52f, hl - 0.01f), v3(wid * 0.48f, bodyH * 0.36f, 0.05f));
  mb.setMaterial(mat::chrome());
  mb.addBox(v3(0, groundClear + bodyH * 0.62f, hl + 0.005f), v3(wid * 0.46f, 0.035f, 0.04f));
  mb.addBox(v3(0, groundClear + bodyH * 0.48f, hl + 0.005f), v3(wid * 0.42f, 0.035f, 0.04f));

  // Front & rear Cambodian-style license plates
  if (lod <= LOD1) {
    mb.setMaterial(mat::concrete({0.94f, 0.95f, 0.97f}));
    mb.addBox(v3(0, groundClear + 0.24f, hl + 0.02f), v3(0.42f, 0.11f, 0.02f));
    mb.addBox(v3(0, groundClear + bodyH * 0.56f, -hl - 0.01f), v3(0.42f, 0.11f, 0.02f));
  }

  // Headlights & wrap-around brake lights
  mb.setMaterial(mat::headlight());
  mb.addBeveledBox(v3(-hw + 0.24f, groundClear + bodyH * 0.62f, hl - 0.02f), v3(0.32f, 0.14f, 0.08f), 0.02f);
  mb.addBeveledBox(v3(hw - 0.24f, groundClear + bodyH * 0.62f, hl - 0.02f), v3(0.32f, 0.14f, 0.08f), 0.02f);

  mb.setMaterial(mat::brakeLight());
  mb.addBeveledBox(v3(-hw + 0.22f, groundClear + bodyH * 0.68f, -hl + 0.02f), v3(0.34f, 0.15f, 0.08f), 0.02f);
  mb.addBeveledBox(v3(hw - 0.22f, groundClear + bodyH * 0.68f, -hl + 0.02f), v3(0.34f, 0.15f, 0.08f), 0.02f);

  // Cabin pillars, sloped windshields, roof, windows, and interior
  float cabLen = len - hoodLen - trunkLen;
  float cabZ = -hl + trunkLen + cabLen * 0.5f;
  float cabBaseY = groundClear + bodyH;
  float roofY = cabBaseY + cabinH;

  if (lod <= LOD1) {
    mb.setMaterial(mat::darkTrim());
    mb.addBox(v3(0, cabBaseY - 0.08f, cabZ + cabLen * 0.36f),
              v3(wid * 0.82f, 0.20f, 0.36f));
    addSteeringWheel(mb, v3(-hw * 0.42f, cabBaseY - 0.04f, cabZ + cabLen * 0.24f), 0.18f, lod);
    addSeat(mb, v3(-hw * 0.42f, cabBaseY - 0.24f, cabZ + 0.05f), 0.48f, lod);
    addSeat(mb, v3(hw * 0.42f, cabBaseY - 0.24f, cabZ + 0.05f), 0.48f, lod);
    if (!isPickup && cabLen > 1.7f) {
      addSeat(mb, v3(0, cabBaseY - 0.24f, cabZ - cabLen * 0.28f), wid * 0.72f, lod);
    }
  }

  // Recessed tinted glass greenhouse
  mb.setMaterial(mat::glass());
  mb.addBeveledBox(v3(0, cabBaseY + cabinH * 0.44f, cabZ - 0.04f),
                   v3(wid * 0.82f, cabinH * 0.84f, cabLen * 0.78f), 0.04f);

  // Angled front windshield & rear glass
  M4 wsRot = matMul(matTranslate(v3(0, cabBaseY + cabinH * 0.46f, cabZ + cabLen * 0.40f)),
                    matRotX(0.48f));
  mb.addBox(v3(0, 0, 0), v3(wid * 0.80f, cabinH * 1.08f, 0.06f), &wsRot);

  float rearSlope = isSuv ? -0.22f : (isPickup ? -0.08f : -0.52f);
  M4 rwRot = matMul(matTranslate(v3(0, cabBaseY + cabinH * 0.46f, cabZ - cabLen * 0.40f)),
                    matRotX(rearSlope));
  mb.addBox(v3(0, 0, 0), v3(wid * 0.78f, cabinH * 1.06f, 0.06f), &rwRot);

  // Roof panel & A/B/C pillars
  mb.setMaterial(mat::carPaint(paintColor));
  float roofLen = isSuv ? cabLen * 0.82f : (isPickup ? cabLen * 0.78f : cabLen * 0.66f);
  mb.addBeveledBox(v3(0, roofY - 0.04f, cabZ - (isSuv ? 0.04f : 0.02f)),
                   v3(wid * 0.84f, 0.08f, roofLen), 0.03f);

  float pillarW = 0.085f;
  for (float sx : {-1.0f, 1.0f}) {
    float px = sx * (wid * 0.41f);
    M4 aPil = matMul(matTranslate(v3(px, cabBaseY + cabinH * 0.48f, cabZ + cabLen * 0.40f)),
                     matRotX(0.48f));
    mb.addBox(v3(0, 0, 0), v3(pillarW, cabinH * 1.12f, 0.08f), &aPil);
    mb.addBox(v3(px, cabBaseY + cabinH * 0.48f, cabZ), v3(pillarW, cabinH * 0.96f, 0.11f));
    M4 cPil = matMul(matTranslate(v3(px, cabBaseY + cabinH * 0.48f, cabZ - cabLen * 0.40f)),
                     matRotX(rearSlope));
    mb.addBox(v3(0, 0, 0), v3(pillarW, cabinH * 1.10f, 0.11f), &cPil);

    if (lod <= LOD1) {
      mb.setMaterial(mat::chrome());
      mb.addBox(v3(sx * (hw + 0.01f), groundClear + bodyH * 0.78f, cabZ + 0.12f),
                v3(0.03f, 0.035f, 0.14f));
      if (lod == LOD0) {
        mb.setMaterial(mat::carPaint(paintColor));
        mb.addBeveledBox(v3(sx * (hw + 0.09f), cabBaseY + 0.08f, cabZ + cabLen * 0.34f),
                         v3(0.17f, 0.10f, 0.08f), 0.02f);
      }
      mb.setMaterial(mat::carPaint(paintColor));
    }
  }

  if (isSuv && lod <= LOD1) {
    mb.setMaterial(mat::darkTrim());
    for (float sx : {-1.0f, 1.0f}) {
      mb.addBox(v3(sx * wid * 0.34f, roofY + 0.04f, cabZ - 0.05f),
                v3(0.05f, 0.05f, roofLen * 0.84f));
    }
  }
  if (lod == LOD0) {
    mb.setMaterial(mat::chrome());
    mb.addCylinder(v3(hw * 0.52f, groundClear + 0.06f, -hl - 0.02f), 0.04f, 0.04f, 0.14f, 8);
  }
}

void buildSportsCoupeBody(MeshData& out, int lod, V3 paintColor) {
  MeshBuilder mb(out);
  const float len = 4.65f, wid = 1.92f;
  const float hw = wid * 0.5f, hl = len * 0.5f;
  const float groundClear = 0.16f;
  const float bodyH = 0.50f, cabinH = 0.50f;
  const float hoodLen = 1.48f, trunkLen = 0.72f;
  const float cabLen = len - hoodLen - trunkLen;
  const float cabZ = -hl + trunkLen + cabLen * 0.5f;
  const float cabBaseY = groundClear + bodyH;
  const float roofY = cabBaseY + cabinH;

  if (lod == LOD3) {
    mb.setMaterial(mat::carPaint(paintColor));
    mb.addBox(v3(0, groundClear + bodyH * 0.5f, 0), v3(wid, bodyH, len));
    mb.setMaterial(mat::glass());
    mb.addBox(v3(0, cabBaseY + cabinH * 0.45f, cabZ), v3(wid * 0.80f, cabinH * 0.90f, cabLen * 0.82f));
    return;
  }

  const float bev = (lod == LOD0) ? 0.055f : 0.03f;
  const float wheelFrontZ = 1.40f, wheelRearZ = -1.36f, archR = 0.40f;
  const float midLen = (wheelFrontZ - archR) - (wheelRearZ + archR);
  const float midZ = (wheelFrontZ - archR + wheelRearZ + archR) * 0.5f;

  // Underbody chassis, front splitter, side skirts & rear diffuser
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, groundClear + 0.06f, 0), v3(wid * 0.68f, 0.12f, len * 0.92f));
  mb.addBeveledBox(v3(0, groundClear + 0.04f, hl - 0.06f), v3(wid * 0.98f, 0.07f, 0.24f), 0.015f);
  mb.addBeveledBox(v3(0, groundClear + 0.07f, midZ), v3(wid * 0.99f, 0.11f, midLen), 0.015f);
  mb.addBeveledBox(v3(0, groundClear + 0.08f, -hl + 0.07f), v3(wid * 0.97f, 0.15f, 0.22f), 0.02f);

  // Main low-slung sculpted coupe body
  mb.setMaterial(mat::carPaint(paintColor));
  const float beltY = groundClear + bodyH * 0.66f;
  const float beltH = bodyH * 0.66f;
  mb.addBeveledBox(v3(0, beltY, 0), v3(wid, beltH, len * 0.96f), bev);
  if (midLen > 0.3f) {
    mb.addBeveledBox(v3(0, groundClear + bodyH * 0.30f, midZ),
                     v3(wid * 0.98f, bodyH * 0.40f, midLen), bev * 0.6f);
  }
  const float noseLen = (hl - 0.06f) - (wheelFrontZ + archR);
  if (noseLen > 0.10f) {
    mb.addBeveledBox(v3(0, groundClear + bodyH * 0.30f, wheelFrontZ + archR + noseLen * 0.5f),
                     v3(wid * 0.94f, bodyH * 0.38f, noseLen), bev * 0.5f);
  }
  const float tailLen = (wheelRearZ - archR) - (-hl + 0.06f);
  if (tailLen > 0.10f) {
    mb.addBeveledBox(v3(0, groundClear + bodyH * 0.30f, -hl + 0.06f + tailLen * 0.5f),
                     v3(wid * 0.96f, bodyH * 0.40f, tailLen), bev * 0.5f);
  }

  // Sporty black fender flare eyebrows (JDM coupe style)
  if (lod <= LOD1) {
    mb.setMaterial(mat::darkTrim());
    for (float wz : {wheelFrontZ, wheelRearZ}) {
      for (float sx : {-1.0f, 1.0f}) {
        mb.addBeveledBox(v3(sx * (hw - 0.02f), groundClear + bodyH * 0.56f, wz),
                         v3(0.11f, 0.09f, archR * 1.92f), 0.02f);
      }
    }
  }

  // Long tapered sport hood
  mb.setMaterial(mat::carPaint(paintColor));
  M4 hoodRot = matMul(matTranslate(v3(0, groundClear + bodyH - 0.02f, hl - hoodLen * 0.5f - 0.04f)),
                      matRotX(0.085f));
  mb.addBeveledBox(v3(0, 0, 0), v3(wid * 0.88f, 0.09f, hoodLen * 0.94f), bev * 0.5f, &hoodRot);

  // Subtle rear lip spoiler on decklid
  mb.addBeveledBox(v3(0, cabBaseY + 0.05f, -hl + 0.14f), v3(wid * 0.88f, 0.06f, 0.16f), 0.018f);

  // Front grille & sleek headlights
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, groundClear + bodyH * 0.44f, hl - 0.01f), v3(wid * 0.54f, bodyH * 0.32f, 0.05f));
  mb.setMaterial(mat::headlight());
  mb.addBeveledBox(v3(-hw + 0.25f, groundClear + bodyH * 0.58f, hl - 0.03f), v3(0.36f, 0.11f, 0.08f), 0.02f);
  mb.addBeveledBox(v3(hw - 0.25f, groundClear + bodyH * 0.58f, hl - 0.03f), v3(0.36f, 0.11f, 0.08f), 0.02f);

  // Full-width sports coupe LED taillight bar + side brake light pods
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, groundClear + bodyH * 0.66f, -hl + 0.01f), v3(wid * 0.88f, 0.14f, 0.05f));
  mb.setMaterial(mat::brakeLight());
  mb.addBeveledBox(v3(0, groundClear + bodyH * 0.66f, -hl + 0.005f), v3(wid * 0.84f, 0.045f, 0.05f), 0.01f);
  mb.addBeveledBox(v3(-hw + 0.23f, groundClear + bodyH * 0.66f, -hl + 0.01f), v3(0.34f, 0.11f, 0.07f), 0.02f);
  mb.addBeveledBox(v3(hw - 0.23f, groundClear + bodyH * 0.66f, -hl + 0.01f), v3(0.34f, 0.11f, 0.07f), 0.02f);

  // Rear license plate
  if (lod <= LOD1) {
    mb.setMaterial(mat::concrete({0.94f, 0.95f, 0.97f}));
    mb.addBox(v3(0, groundClear + bodyH * 0.42f, -hl - 0.01f), v3(0.42f, 0.11f, 0.02f));
  }

  // Fastback coupe cabin: dark tinted greenhouse, sloped windshield & fastback rear glass
  mb.setMaterial(mat::glass());
  mb.addBeveledBox(v3(0, cabBaseY + cabinH * 0.42f, cabZ + 0.04f),
                   v3(wid * 0.78f, cabinH * 0.82f, cabLen * 0.62f), 0.04f);

  M4 wsRot = matMul(matTranslate(v3(0, cabBaseY + cabinH * 0.44f, cabZ + cabLen * 0.36f)),
                    matRotX(0.58f));
  mb.addBox(v3(0, 0, 0), v3(wid * 0.76f, cabinH * 1.10f, 0.06f), &wsRot);

  // Long sleek fastback rear glass
  const float rearSlope = -0.78f;
  M4 rwRot = matMul(matTranslate(v3(0, cabBaseY + cabinH * 0.40f, cabZ - cabLen * 0.38f)),
                    matRotX(rearSlope));
  mb.addBox(v3(0, 0, 0), v3(wid * 0.75f, cabinH * 1.28f, 0.06f), &rwRot);

  // Rear window louvers (classic JDM sports coupe detail)
  if (lod <= LOD1) {
    mb.setMaterial(mat::darkTrim());
    for (int lv = 0; lv < 5; lv++) {
      float t = (lv - 2) * 0.13f;
      mb.addBox(v3(0, t, -0.045f), v3(wid * 0.70f, 0.025f, 0.055f), &rwRot);
    }
  }

  // Sleek coupe roof & A/C pillars
  mb.setMaterial(mat::carPaint(paintColor));
  mb.addBeveledBox(v3(0, roofY - 0.04f, cabZ + 0.04f), v3(wid * 0.78f, 0.07f, cabLen * 0.46f), 0.03f);
  const float pillarW = 0.08f;
  for (float sx : {-1.0f, 1.0f}) {
    const float px = sx * (wid * 0.39f);
    M4 aPil = matMul(matTranslate(v3(px, cabBaseY + cabinH * 0.46f, cabZ + cabLen * 0.36f)),
                     matRotX(0.58f));
    mb.addBox(v3(0, 0, 0), v3(pillarW, cabinH * 1.12f, 0.075f), &aPil);
    M4 cPil = matMul(matTranslate(v3(px, cabBaseY + cabinH * 0.42f, cabZ - cabLen * 0.38f)),
                     matRotX(rearSlope));
    mb.addBox(v3(0, 0, 0), v3(pillarW * 1.2f, cabinH * 1.30f, 0.09f), &cPil);

    if (lod <= LOD1) {
      mb.setMaterial(mat::chrome());
      mb.addBox(v3(sx * (hw + 0.01f), groundClear + bodyH * 0.76f, cabZ + 0.04f),
                v3(0.025f, 0.03f, 0.13f));
      if (lod == LOD0) {
        mb.setMaterial(mat::carPaint(paintColor));
        mb.addBeveledBox(v3(sx * (hw + 0.08f), cabBaseY + 0.07f, cabZ + cabLen * 0.32f),
                         v3(0.16f, 0.09f, 0.07f), 0.02f);
      }
      mb.setMaterial(mat::carPaint(paintColor));
    }
  }

  // Dual chrome sport exhausts
  if (lod <= LOD1) {
    mb.setMaterial(mat::chrome());
    for (float sx : {-1.0f, 1.0f}) {
      mb.addCylinder(v3(sx * hw * 0.56f, groundClear + 0.06f, -hl - 0.02f), 0.042f, 0.042f, 0.14f, 8);
    }
  }
}

void buildTukTukBody(MeshData& out, int lod) {
  MeshBuilder mb(out);
  if (lod == LOD3) {
    mb.setMaterial(mat::carPaint({0.76f, 0.12f, 0.14f}));
    mb.addBox(v3(0, 0.90f, 0), v3(1.40f, 1.50f, 2.95f));
    return;
  }

  // Glossy black Honda Dream-style motorbike material (rough=0.24 stays black under uUsePaint)
  const PbrMat motoBlack = {{0.06f, 0.06f, 0.07f}, 0.24f, 0.28f, 1.0f, 0.0f};
  const PbrMat maroonSeat = {{0.44f, 0.07f, 0.09f}, 0.65f, 0.0f, 1.0f, 0.0f};

  // Lower chassis frame & hitch bar connecting moto to Remork carriage
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, 0.32f, -0.15f), v3(1.18f, 0.10f, 2.25f));
  mb.addBox(v3(0, 0.44f, 0.08f), v3(0.14f, 0.10f, 0.72f));

  // Front black Honda-style motorcycle towing the Cambodian Remork
  mb.setMaterial(mat::steel());
  mb.addBox(v3(0, 0.48f, 0.72f), v3(0.24f, 0.28f, 0.55f));  // engine block
  mb.setMaterial(motoBlack);
  mb.addBeveledBox(v3(0, 0.72f, 0.90f), v3(0.32f, 0.30f, 0.32f), 0.04f);  // front fairing
  mb.addBeveledBox(v3(0, 0.66f, 0.68f), v3(0.26f, 0.22f, 0.38f), 0.03f);  // step-through body
  mb.addBeveledBox(v3(0, 0.42f, 1.06f), v3(0.14f, 0.08f, 0.34f), 0.02f);  // front mudguard
  mb.setMaterial(mat::interiorSeat());
  mb.addBeveledBox(v3(0, 0.76f, 0.46f), v3(0.26f, 0.10f, 0.54f), 0.03f);  // rider saddle
  mb.setMaterial(mat::chrome());
  M4 forkRot = matMul(matTranslate(v3(0, 0.64f, 0.96f)), matRotX(0.32f));
  mb.addCylinder(v3(-0.07f, -0.32f, 0), 0.022f, 0.022f, 0.66f, 6, true, true, &forkRot);
  mb.addCylinder(v3(0.07f, -0.32f, 0), 0.022f, 0.022f, 0.66f, 6, true, true, &forkRot);
  mb.addBox(v3(0, 1.00f, 0.86f), v3(0.66f, 0.038f, 0.038f));  // handlebars
  if (lod <= LOD1) {
    mb.addBox(v3(0.18f, 0.32f, 0.42f), v3(0.06f, 0.07f, 0.68f));  // chrome muffler
  }

  // Red & Ornate Gold Cambodian Remork rear passenger carriage
  mb.setMaterial(mat::carPaint({0.72f, 0.09f, 0.11f}));
  // Carriage floor & side/rear walls
  mb.addBeveledBox(v3(0, 0.46f, -0.78f), v3(1.36f, 0.18f, 1.38f), 0.03f);
  mb.addBeveledBox(v3(-0.63f, 0.68f, -0.78f), v3(0.10f, 0.38f, 1.36f), 0.03f);
  mb.addBeveledBox(v3(0.63f, 0.68f, -0.78f), v3(0.10f, 0.38f, 1.36f), 0.03f);
  mb.addBeveledBox(v3(0, 0.74f, -1.41f), v3(1.34f, 0.48f, 0.10f), 0.03f);

  // Ornate gold trim along top rail & backrest frame
  mb.setMaterial(mat::gold());
  mb.addBox(v3(-0.63f, 0.89f, -0.78f), v3(0.12f, 0.05f, 1.38f));
  mb.addBox(v3(0.63f, 0.89f, -0.78f), v3(0.12f, 0.05f, 1.38f));
  mb.addBox(v3(0, 1.00f, -1.41f), v3(1.36f, 0.07f, 0.12f));
  if (lod <= LOD1) {
    // Decorative gold corner finials & side molding
    mb.addBox(v3(0, 0.60f, -1.465f), v3(1.22f, 0.04f, 0.02f));
    mb.addBox(v3(-0.685f, 0.62f, -0.78f), v3(0.02f, 0.04f, 1.24f));
    mb.addBox(v3(0.685f, 0.62f, -0.78f), v3(0.02f, 0.04f, 1.24f));
  }

  // Plush maroon upholstered passenger bench
  mb.setMaterial(maroonSeat);
  mb.addBeveledBox(v3(0, 0.58f, -1.04f), v3(1.14f, 0.14f, 0.50f), 0.03f);
  mb.addBeveledBox(v3(0, 0.84f, -1.30f), v3(1.14f, 0.42f, 0.12f), 0.03f);

  // Rear wheel mudguards
  mb.setMaterial(mat::darkTrim());
  mb.addBeveledBox(v3(-0.64f, 0.54f, -0.92f), v3(0.18f, 0.06f, 0.52f), 0.02f);
  mb.addBeveledBox(v3(0.64f, 0.54f, -0.92f), v3(0.18f, 0.06f, 0.52f), 0.02f);

  // Canopy roof & 4 slender chrome support poles
  mb.setMaterial(mat::chrome());
  for (float sx : {-0.59f, 0.59f}) {
    for (float sz : {-0.18f, -1.36f}) {
      mb.addCylinder(v3(sx, 0.86f, sz), 0.020f, 0.020f, 0.94f, lod == LOD0 ? 8 : 5);
    }
  }
  // Curved red canopy roof + gold edge trim
  mb.setMaterial(mat::carPaint({0.76f, 0.11f, 0.13f}));
  mb.addBeveledBox(v3(0, 1.80f, -0.78f), v3(1.38f, 0.10f, 1.50f), 0.045f);
  mb.addBeveledBox(v3(0, 1.86f, -0.78f), v3(1.18f, 0.06f, 1.38f), 0.03f);
  mb.setMaterial(mat::gold());
  mb.addBox(v3(0, 1.75f, -0.78f), v3(1.40f, 0.03f, 1.52f));

  // Headlight & tail lights
  mb.setMaterial(mat::headlight());
  mb.addCylinder(v3(0, 0.82f, 1.07f), 0.08f, 0.08f, 0.05f, 8);
  mb.setMaterial(mat::brakeLight());
  mb.addBox(v3(-0.48f, 0.56f, -1.48f), v3(0.16f, 0.09f, 0.04f));
  mb.addBox(v3(0.48f, 0.56f, -1.48f), v3(0.16f, 0.09f, 0.04f));
}

void buildMotoBody(MeshData& out, int lod) {
  MeshBuilder mb(out);
  if (lod == LOD3) {
    mb.setMaterial(mat::carPaint({0.06f, 0.06f, 0.07f}));
    mb.addBox(v3(0, 0.68f, 0), v3(0.46f, 0.85f, 1.85f));
    return;
  }
  // Frame & engine block
  mb.setMaterial(mat::steel());
  mb.addBox(v3(0, 0.52f, 0.0f), v3(0.28f, 0.36f, 0.95f));
  // Fuel tank & fairing
  mb.setMaterial(mat::carPaint({0.06f, 0.06f, 0.07f}));  // black motorbike, like the reference
  mb.addBeveledBox(v3(0, 0.80f, 0.24f), v3(0.32f, 0.24f, 0.52f), 0.05f);
  mb.addBeveledBox(v3(0, 0.78f, 0.62f), v3(0.38f, 0.36f, 0.28f), 0.04f);
  // Saddle seat
  mb.setMaterial(mat::interiorSeat());
  mb.addBeveledBox(v3(0, 0.76f, -0.32f), v3(0.28f, 0.12f, 0.68f), 0.04f);
  // Front fork & handlebars
  mb.setMaterial(mat::chrome());
  M4 forkRot = matMul(matTranslate(v3(0, 0.72f, 0.62f)), matRotX(0.35f));
  mb.addCylinder(v3(-0.08f, -0.35f, 0), 0.025f, 0.025f, 0.72f, 6, true, true, &forkRot);
  mb.addCylinder(v3(0.08f, -0.35f, 0), 0.025f, 0.025f, 0.72f, 6, true, true, &forkRot);
  mb.addBox(v3(0, 1.06f, 0.52f), v3(0.68f, 0.04f, 0.04f));
  // Exhaust pipe
  if (lod <= LOD1) {
    mb.addBox(v3(0.20f, 0.34f, -0.45f), v3(0.07f, 0.08f, 0.85f));
  }
  // Headlight & tail light
  mb.setMaterial(mat::headlight());
  mb.addBox(v3(0, 0.90f, 0.78f), v3(0.18f, 0.12f, 0.05f));
  mb.setMaterial(mat::brakeLight());
  mb.addBox(v3(0, 0.76f, -0.82f), v3(0.14f, 0.08f, 0.04f));
}

void buildBusBody(MeshData& out, int lod) {
  MeshBuilder mb(out);
  float len = 10.6f, wid = 2.48f, h = 2.85f;
  float hw = wid * 0.5f, hl = len * 0.5f;
  if (lod == LOD3) {
    mb.setMaterial(mat::carPaint({0.16f, 0.44f, 0.78f}));
    mb.addBox(v3(0, 0.35f + h * 0.5f, 0), v3(wid, h, len));
    return;
  }
  // Lower body & bumpers
  mb.setMaterial(mat::carPaint({0.16f, 0.44f, 0.78f}));
  mb.addBeveledBox(v3(0, 0.36f + 0.65f, 0), v3(wid, 1.30f, len), 0.06f);
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, 0.42f, hl - 0.05f), v3(wid * 0.98f, 0.26f, 0.16f));
  mb.addBox(v3(0, 0.42f, -hl + 0.05f), v3(wid * 0.98f, 0.26f, 0.16f));

  // Window band + pillars + roof
  mb.setMaterial(mat::glass());
  mb.addBox(v3(0, 0.36f + 1.85f, 0), v3(wid * 0.96f, 1.05f, len * 0.96f));
  mb.setMaterial(mat::carPaint({0.92f, 0.94f, 0.96f}));
  mb.addBeveledBox(v3(0, 0.36f + h - 0.14f, 0), v3(wid, 0.28f, len), 0.05f);

  // Window pillars along sides
  int bays = (lod == LOD0) ? 6 : 4;
  for (int i = 0; i <= bays; i++) {
    float z = -hl + 0.4f + (static_cast<float>(i) / bays) * (len - 0.8f);
    mb.addBox(v3(-hw + 0.03f, 0.36f + 1.85f, z), v3(0.08f, 1.08f, 0.16f));
    mb.addBox(v3(hw - 0.03f, 0.36f + 1.85f, z), v3(0.08f, 1.08f, 0.16f));
  }
  // Roof AC pods
  if (lod <= LOD1) {
    mb.setMaterial(mat::concrete({0.82f, 0.84f, 0.86f}));
    mb.addBeveledBox(v3(0, 0.36f + h + 0.14f, 1.5f), v3(1.50f, 0.28f, 1.80f), 0.04f);
    mb.addBeveledBox(v3(0, 0.36f + h + 0.14f, -2.0f), v3(1.50f, 0.28f, 1.80f), 0.04f);
    // Driver steering wheel & passenger seat rows
    addSteeringWheel(mb, v3(-hw * 0.55f, 1.15f, hl - 0.85f), 0.22f, lod);
    for (int r = 0; r < 4; r++) {
      float sz = hl - 2.0f - r * 1.9f;
      addSeat(mb, v3(-hw * 0.52f, 0.85f, sz), 0.78f, lod);
      addSeat(mb, v3(hw * 0.52f, 0.85f, sz), 0.78f, lod);
    }
  }
  mb.setMaterial(mat::headlight());
  mb.addBox(v3(-hw + 0.28f, 0.72f, hl - 0.01f), v3(0.34f, 0.18f, 0.05f));
  mb.addBox(v3(hw - 0.28f, 0.72f, hl - 0.01f), v3(0.34f, 0.18f, 0.05f));
  mb.setMaterial(mat::brakeLight());
  mb.addBox(v3(-hw + 0.24f, 0.85f, -hl + 0.01f), v3(0.24f, 0.32f, 0.05f));
  mb.addBox(v3(hw - 0.24f, 0.85f, -hl + 0.01f), v3(0.24f, 0.32f, 0.05f));
}

void buildTruckBody(MeshData& out, int lod) {
  MeshBuilder mb(out);
  float len = 7.8f, wid = 2.42f;
  float hw = wid * 0.5f, hl = len * 0.5f;
  if (lod == LOD3) {
    mb.setMaterial(mat::carPaint({0.84f, 0.84f, 0.82f}));
    mb.addBox(v3(0, 1.55f, -0.9f), v3(wid, 2.40f, 5.2f));
    mb.setMaterial(mat::carPaint({0.72f, 0.22f, 0.16f}));
    mb.addBox(v3(0, 1.35f, 2.5f), v3(wid * 0.94f, 2.00f, 2.1f));
    return;
  }
  // Chassis rails
  mb.setMaterial(mat::darkTrim());
  mb.addBox(v3(0, 0.58f, 0), v3(wid * 0.65f, 0.24f, len * 0.94f));

  // Cab-over front cabin
  mb.setMaterial(mat::carPaint({0.74f, 0.22f, 0.16f}));
  mb.addBeveledBox(v3(0, 1.48f, hl - 1.15f), v3(wid * 0.94f, 1.78f, 2.15f), 0.07f);
  mb.setMaterial(mat::glass());
  mb.addBox(v3(0, 1.88f, hl - 0.58f), v3(wid * 0.86f, 0.76f, 1.12f));
  mb.setMaterial(mat::chrome());
  mb.addBox(v3(0, 1.06f, hl - 0.04f), v3(wid * 0.64f, 0.54f, 0.08f));

  if (lod <= LOD1) {
    addSteeringWheel(mb, v3(-hw * 0.45f, 1.46f, hl - 0.95f), 0.24f, lod);
    addSeat(mb, v3(-hw * 0.45f, 1.18f, hl - 1.25f), 0.54f, lod);
    addSeat(mb, v3(hw * 0.45f, 1.18f, hl - 1.25f), 0.54f, lod);
  }

  // Rear cargo box
  mb.setMaterial(mat::concrete({0.86f, 0.86f, 0.84f}));
  mb.addBeveledBox(v3(0, 1.96f, -1.15f), v3(wid, 2.48f, 5.10f), 0.05f);

  mb.setMaterial(mat::headlight());
  mb.addBox(v3(-hw + 0.26f, 0.78f, hl - 0.02f), v3(0.30f, 0.16f, 0.05f));
  mb.addBox(v3(hw - 0.26f, 0.78f, hl - 0.02f), v3(0.30f, 0.16f, 0.05f));
  mb.setMaterial(mat::brakeLight());
  mb.addBox(v3(-hw + 0.26f, 0.72f, -hl + 0.02f), v3(0.28f, 0.14f, 0.05f));
  mb.addBox(v3(hw - 0.26f, 0.72f, -hl + 0.02f), v3(0.28f, 0.14f, 0.05f));
}

void buildWheelLODs(LODGroup& wheelGroup, float radius, float width) {
  wheelGroup.name = "wheel";
  int segs[LOD_COUNT] = {24, 16, 10, 6};
  int spokes[LOD_COUNT] = {5, 5, 3, 0};
  for (int l = 0; l < LOD_COUNT; l++) {
    MeshBuilder mb(wheelGroup.lods[l]);
    mb.addWheel(v3(0, 0, 0), radius, width, segs[l], 0.58f, spokes[l]);
    wheelGroup.lods[l].computeBounds();
  }
}

}  // namespace

void VehicleMeshLibrary::buildAll() {
  assets_.clear();
  assets_.resize(VEH_MODEL_COUNT);

  // 0: VEH_SUV
  {
    VehicleAsset& a = assets_[VEH_SUV];
    a.body.name = "SUV";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildFourWheelCarBody(a.body.lods[l], l, {0.84f, 0.85f, 0.88f},
                            4.85f, 1.90f, 0.68f, 0.74f, 1.25f, 0.48f, true, false);
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.39f, 0.26f);
    a.wheels = {
        {{-0.86f, 0.39f, 1.48f}, 0.39f, 0.26f, true},
        {{0.86f, 0.39f, 1.48f}, 0.39f, 0.26f, true},
        {{-0.86f, 0.39f, -1.46f}, 0.39f, 0.26f, false},
        {{0.86f, 0.39f, -1.46f}, 0.39f, 0.26f, false},
    };
    a.collision = {{0, 0.86f, 0}, {0.95f, 0.86f, 2.45f}};
  }

  // 1: VEH_SEDAN (Sports Coupe)
  {
    VehicleAsset& a = assets_[VEH_SEDAN];
    a.body.name = "SportsCoupe";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildSportsCoupeBody(a.body.lods[l], l, {0.76f, 0.12f, 0.14f});
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.35f, 0.25f);
    a.wheels = {
        {{-0.86f, 0.35f, 1.40f}, 0.35f, 0.25f, true},
        {{0.86f, 0.35f, 1.40f}, 0.35f, 0.25f, true},
        {{-0.86f, 0.35f, -1.36f}, 0.35f, 0.25f, false},
        {{0.86f, 0.35f, -1.36f}, 0.35f, 0.25f, false},
    };
    a.collision = {{0, 0.65f, 0}, {0.96f, 0.65f, 2.33f}};
  }

  // 2: VEH_TUKTUK
  {
    VehicleAsset& a = assets_[VEH_TUKTUK];
    a.body.name = "TukTuk";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildTukTukBody(a.body.lods[l], l);
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.25f, 0.14f);
    a.wheels = {
        {{0.0f, 0.25f, 1.06f}, 0.25f, 0.14f, true},
        {{-0.64f, 0.25f, -0.92f}, 0.25f, 0.14f, false},
        {{0.64f, 0.25f, -0.92f}, 0.25f, 0.14f, false},
    };
    a.collision = {{0, 0.92f, 0}, {0.72f, 0.92f, 1.55f}};
  }

  // 3: VEH_MOTO
  {
    VehicleAsset& a = assets_[VEH_MOTO];
    a.body.name = "Motorcycle";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildMotoBody(a.body.lods[l], l);
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.30f, 0.11f);
    a.wheels = {
        {{0.0f, 0.30f, 0.68f}, 0.30f, 0.11f, true},
        {{0.0f, 0.30f, -0.66f}, 0.30f, 0.11f, false},
    };
    a.collision = {{0, 0.72f, 0}, {0.39f, 0.72f, 1.00f}};
  }

  // 4: VEH_PICKUP
  {
    VehicleAsset& a = assets_[VEH_PICKUP];
    a.body.name = "Pickup";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildFourWheelCarBody(a.body.lods[l], l, {0.22f, 0.34f, 0.28f},
                            5.30f, 1.92f, 0.74f, 0.74f, 1.32f, 1.85f, false, true);
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.42f, 0.28f);
    a.wheels = {
        {{-0.88f, 0.42f, 1.68f}, 0.42f, 0.28f, true},
        {{0.88f, 0.42f, 1.68f}, 0.42f, 0.28f, true},
        {{-0.88f, 0.42f, -1.58f}, 0.42f, 0.28f, false},
        {{0.88f, 0.42f, -1.58f}, 0.42f, 0.28f, false},
    };
    a.collision = {{0, 0.93f, 0}, {0.96f, 0.93f, 2.68f}};
  }

  // 5: VEH_BUS
  {
    VehicleAsset& a = assets_[VEH_BUS];
    a.body.name = "Bus";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildBusBody(a.body.lods[l], l);
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.50f, 0.30f);
    a.wheels = {
        {{-1.10f, 0.50f, 3.30f}, 0.50f, 0.30f, true},
        {{1.10f, 0.50f, 3.30f}, 0.50f, 0.30f, true},
        {{-1.10f, 0.50f, -2.50f}, 0.50f, 0.30f, false},
        {{1.10f, 0.50f, -2.50f}, 0.50f, 0.30f, false},
        {{-1.10f, 0.50f, -3.65f}, 0.50f, 0.30f, false},
        {{1.10f, 0.50f, -3.65f}, 0.50f, 0.30f, false},
    };
    a.collision = {{0, 1.60f, 0}, {1.24f, 1.60f, 5.30f}};
  }

  // 6: VEH_TRUCK
  {
    VehicleAsset& a = assets_[VEH_TRUCK];
    a.body.name = "Truck";
    for (int l = 0; l < LOD_COUNT; l++) {
      buildTruckBody(a.body.lods[l], l);
      a.body.lods[l].computeBounds();
    }
    buildWheelLODs(a.wheel, 0.50f, 0.30f);
    a.wheels = {
        {{-1.06f, 0.50f, 2.65f}, 0.50f, 0.30f, true},
        {{1.06f, 0.50f, 2.65f}, 0.50f, 0.30f, true},
        {{-1.06f, 0.50f, -1.65f}, 0.50f, 0.30f, false},
        {{1.06f, 0.50f, -1.65f}, 0.50f, 0.30f, false},
        {{-1.06f, 0.50f, -2.85f}, 0.50f, 0.30f, false},
        {{1.06f, 0.50f, -2.85f}, 0.50f, 0.30f, false},
    };
    a.collision = {{0, 1.65f, 0}, {1.21f, 1.65f, 3.90f}};
  }
}

const VehicleAsset& VehicleMeshLibrary::get(int model) const {
  if (model < 0 || model >= static_cast<int>(assets_.size())) return assets_[0];
  return assets_[model];
}

}  // namespace pp
