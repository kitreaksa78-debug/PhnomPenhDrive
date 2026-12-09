// Loading / splash screen: one textured quad (assets/splash.png) plus a progress bar.
// Uses its own tiny GL program so it can draw before the renderer has been created.
#pragma once

#include <GLES3/gl3.h>

#include <cstdint>
#include <vector>

#include "pp_image.h"

namespace pp {

class Splash {
 public:
  bool ready() const { return prog_ != 0; }

  // GL context must be current. `png` is the content of assets/splash.png.
  bool init(const std::vector<uint8_t>& png) {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!decodeImageRGBA(png.data(), png.size(), &w, &h, &rgba)) return false;
    imgW_ = w;
    imgH_ = h;

    static const char* kVs = R"GLSL(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
out vec2 vUv;
void main() { gl_Position = vec4(aPos, 0.0, 1.0); vUv = aUv; }
)GLSL";
    static const char* kFs = R"GLSL(#version 300 es
precision mediump float;
uniform sampler2D uTex;
uniform vec4 uColor;
uniform int uMode;
in vec2 vUv;
out vec4 oColor;
void main() {
  if (uMode == 0) oColor = vec4(texture(uTex, vUv).rgb, uColor.a);
  else oColor = uColor;
}
)GLSL";
    const GLuint vs = compile(GL_VERTEX_SHADER, kVs);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, kFs);
    if (!vs || !fs) return false;
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
      glDeleteProgram(p);
      return false;
    }
    uTex_ = glGetUniformLocation(p, "uTex");
    uColor_ = glGetUniformLocation(p, "uColor");
    uMode_ = glGetUniformLocation(p, "uMode");

    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenBuffers(1, &vbo_);
    prog_ = p;
    return true;
  }

  void shutdown() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (tex_) glDeleteTextures(1, &tex_);
    if (prog_) glDeleteProgram(prog_);
    vbo_ = tex_ = prog_ = 0;
  }

  // alpha 1 = opaque (loading), <1 = fading out over the game.
  void draw(int viewW, int viewH, float progress, float alpha) {
    if (!prog_ || viewW <= 0 || viewH <= 0) return;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    // "Cover" fit: fill the screen, crop the overflowing axis evenly.
    const float sa = static_cast<float>(viewW) / viewH;
    const float ia = static_cast<float>(imgW_) / imgH_;
    float u0 = 0.0f, u1 = 1.0f, v0 = 0.0f, v1 = 1.0f;
    if (sa > ia) {
      const float f = ia / sa;
      v0 = (1.0f - f) * 0.5f;
      v1 = v0 + f;
    } else {
      const float f = sa / ia;
      u0 = (1.0f - f) * 0.5f;
      u1 = u0 + f;
    }

    glViewport(0, 0, viewW, viewH);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(prog_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));

    // Background art.
    const float quad[16] = {-1, 1, u0, v0, 1, 1, u1, v0, -1, -1, u0, v1, 1, -1, u1, v1};
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glUniform1i(uTex_, 0);
    glUniform1i(uMode_, 0);
    glUniform4f(uColor_, 1, 1, 1, alpha);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    // Progress bar (screen space, independent of the crop).
    glUniform1i(uMode_, 1);
    const float x0 = -0.60f, x1 = 0.60f, y0 = -0.90f, y1 = -0.872f;
    rect(x0 - 0.004f, y0 - 0.008f, x1 + 0.004f, y1 + 0.008f, 0.0f, 0.0f, 0.0f, 0.55f * alpha);
    rect(x0, y0, x1, y1, 1.0f, 1.0f, 1.0f, 0.16f * alpha);
    if (progress > 0.002f) {
      const float xe = x0 + (x1 - x0) * progress;
      rect(x0, y0, xe, y1, 1.0f, 0.74f, 0.20f, alpha);
      rect(x0, y1 - (y1 - y0) * 0.45f, xe, y1, 1.0f, 0.93f, 0.55f, 0.55f * alpha);
    }
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }

 private:
  static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      glDeleteShader(s);
      return 0;
    }
    return s;
  }

  void rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
    const float q[16] = {x0, y1, 0, 0, x1, y1, 0, 0, x0, y0, 0, 0, x1, y0, 0, 0};
    glUniform4f(uColor_, r, g, b, a);
    glBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }

  GLuint prog_ = 0, vbo_ = 0, tex_ = 0;
  GLint uTex_ = -1, uColor_ = -1, uMode_ = -1;
  int imgW_ = 1, imgH_ = 1;
};

}  // namespace pp
