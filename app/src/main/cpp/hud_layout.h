// One place for the on-screen control layout.
// main.cpp tests touches with these values and render_gl.cpp draws with them,
// so a button can never sit in a different place from the one you tap.
//
// Units: x and y are "height units" measured from the screen centre
// (y up). The renderer draws HUD vertices in the same units.
#pragma once

#include <algorithm>

namespace pp {
namespace hud {

struct Layout {
  float w = 0.0f, h = 0.0f;
  float ax = 1.0f;   // width / height

  // Left pad: walk on foot, steer while driving.
  float stickX = 0.0f, stickY = 0.0f, stickR = 0.0f;

  // On foot: enter car, jump, run.
  float carX = 0.0f, carY = 0.0f, carR = 0.0f;
  float jumpX = 0.0f, jumpY = 0.0f, jumpR = 0.0f;
  float runX = 0.0f, runY = 0.0f, runR = 0.0f;
  float punchX = 0.0f, punchY = 0.0f, punchR = 0.0f;

  // Driving: gas, brake, get out.
  float gasX = 0.0f, gasY = 0.0f, gasR = 0.0f;
  float brakeX = 0.0f, brakeY = 0.0f, brakeR = 0.0f;
  float exitX = 0.0f, exitY = 0.0f, exitR = 0.0f;

  // Tour: jump the car to the next real place (driving only).
  float placeX = 0.0f, placeY = 0.0f, placeR = 0.0f;

  // Circular minimap, in pixels (origin top left).
  float mapCX = 0.0f, mapCY = 0.0f, mapR = 0.0f;

  float px(float ux) const { return w * 0.5f + ux * (h * 0.5f); }
  float py(float uy) const { return h * 0.5f - uy * (h * 0.5f); }
  float ps(float us) const { return us * (h * 0.5f); }
};

inline Layout makeLayout(float w, float h) {
  Layout l;
  l.w = w;
  l.h = h;
  l.ax = h > 0.0f ? w / h : 1.0f;

  l.stickX = 0.30f - l.ax;
  l.stickY = 0.06f;
  l.stickR = 0.185f;

  l.carX = l.ax - 0.30f;
  l.carY = -0.12f;
  l.carR = 0.140f;

  l.jumpX = l.ax - 0.30f;
  l.jumpY = -0.52f;
  l.jumpR = 0.130f;

  l.runX = l.ax - 0.66f;
  l.runY = -0.70f;
  l.runR = 0.130f;

  l.punchX = l.ax - 0.74f;
  l.punchY = -0.34f;
  l.punchR = 0.125f;

  l.gasX = l.ax - 0.30f;
  l.gasY = -0.55f;
  l.gasR = 0.185f;

  l.brakeX = l.ax - 0.74f;
  l.brakeY = -0.70f;
  l.brakeR = 0.135f;

  l.exitX = l.ax - 0.30f;
  l.exitY = -0.16f;
  l.exitR = 0.115f;

  l.placeX = l.ax - 0.60f;
  l.placeY = -0.30f;
  l.placeR = 0.085f;

  // The circle sits in the top-left corner and is as wide as the old square.
  l.mapR = std::min(w, h) * 0.150f;
  l.mapCX = 0.045f * w + l.mapR;
  l.mapCY = 0.055f * h + l.mapR;
  return l;
}

// True when a pixel is inside a round button.
inline bool hitCircle(float x, float y, float cx, float cy, float r) {
  const float dx = x - cx, dy = y - cy;
  return dx * dx + dy * dy <= r * r;
}

}  // namespace hud
}  // namespace pp
