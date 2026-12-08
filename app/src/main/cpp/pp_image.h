// Lightweight PNG & PPTX0001 image decoder for Phnom Penh Drive (uses NDK zlib).
#pragma once

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace pp {

inline uint32_t readBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) |
         (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) |
         static_cast<uint32_t>(p[3]);
}

inline int paethPredictor(int a, int b, int c) {
  int p = a + b - c;
  int pa = std::abs(p - a);
  int pb = std::abs(p - b);
  int pc = std::abs(p - c);
  if (pa <= pb && pa <= pc) return a;
  if (pb <= pc) return b;
  return c;
}

inline bool decodeImageRGBA(const uint8_t* data, size_t size, int* outW, int* outH,
                            std::vector<uint8_t>* outRGBA) {
  if (!data || size < 16 || !outW || !outH || !outRGBA) return false;

  // Legacy PPTX0001 raw RGBA format
  if (std::memcmp(data, "PPTX0001", 8) == 0) {
    uint16_t w = 0, h = 0;
    std::memcpy(&w, data + 8, 2);
    std::memcpy(&h, data + 10, 2);
    const size_t need = 14 + static_cast<size_t>(w) * h * 4;
    if (w == 0 || h == 0 || size < need) return false;
    *outW = w;
    *outH = h;
    outRGBA->assign(data + 14, data + need);
    return true;
  }

  // Standard PNG signature
  static const uint8_t kPngSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (std::memcmp(data, kPngSig, 8) != 0) return false;

  uint32_t width = 0, height = 0;
  uint8_t bitDepth = 0, colorType = 0, interlace = 0;
  bool gotIHDR = false;
  std::vector<uint8_t> idat;

  size_t pos = 8;
  while (pos + 12 <= size) {
    const uint32_t chunkLen = readBE32(data + pos);
    const uint8_t* type = data + pos + 4;
    pos += 8;
    if (pos + chunkLen + 4 > size) return false;

    if (std::memcmp(type, "IHDR", 4) == 0 && chunkLen >= 13) {
      width = readBE32(data + pos);
      height = readBE32(data + pos + 4);
      bitDepth = data[pos + 8];
      colorType = data[pos + 9];
      interlace = data[pos + 12];
      gotIHDR = true;
    } else if (std::memcmp(type, "IDAT", 4) == 0) {
      idat.insert(idat.end(), data + pos, data + pos + chunkLen);
    } else if (std::memcmp(type, "IEND", 4) == 0) {
      break;
    }
    pos += chunkLen + 4;
  }

  if (!gotIHDR || width == 0 || height == 0 || width > 4096 || height > 4096) return false;
  if (bitDepth != 8 || interlace != 0) return false;

  int channels = 0;
  if (colorType == 0) channels = 1;       // Grayscale
  else if (colorType == 2) channels = 3;  // RGB
  else if (colorType == 4) channels = 2;  // Grayscale + Alpha
  else if (colorType == 6) channels = 4;  // RGBA
  else return false;

  const size_t stride = static_cast<size_t>(width) * channels;
  const size_t rawSize = static_cast<size_t>(height) * (1 + stride);
  std::vector<uint8_t> raw(rawSize);
  uLongf destLen = static_cast<uLongf>(rawSize);
  if (uncompress(raw.data(), &destLen, idat.data(), static_cast<uLong>(idat.size())) != Z_OK ||
      destLen != rawSize) {
    return false;
  }

  std::vector<uint8_t> prev(stride, 0), curr(stride, 0);
  outRGBA->resize(static_cast<size_t>(width) * height * 4);

  for (uint32_t y = 0; y < height; y++) {
    const uint8_t filter = raw[y * (1 + stride)];
    const uint8_t* src = &raw[y * (1 + stride) + 1];
    for (size_t x = 0; x < stride; x++) {
      const int a = (x >= static_cast<size_t>(channels)) ? curr[x - channels] : 0;
      const int b = prev[x];
      const int c = (x >= static_cast<size_t>(channels)) ? prev[x - channels] : 0;
      int val = src[x];
      if (filter == 1) val += a;
      else if (filter == 2) val += b;
      else if (filter == 3) val += (a + b) >> 1;
      else if (filter == 4) val += paethPredictor(a, b, c);
      curr[x] = static_cast<uint8_t>(val & 0xFF);
    }

    uint8_t* dst = &(*outRGBA)[static_cast<size_t>(y) * width * 4];
    for (uint32_t x = 0; x < width; x++) {
      if (channels == 4) {
        dst[x * 4 + 0] = curr[x * 4 + 0];
        dst[x * 4 + 1] = curr[x * 4 + 1];
        dst[x * 4 + 2] = curr[x * 4 + 2];
        dst[x * 4 + 3] = curr[x * 4 + 3];
      } else if (channels == 3) {
        dst[x * 4 + 0] = curr[x * 3 + 0];
        dst[x * 4 + 1] = curr[x * 3 + 1];
        dst[x * 4 + 2] = curr[x * 3 + 2];
        dst[x * 4 + 3] = 255;
      } else if (channels == 2) {
        dst[x * 4 + 0] = dst[x * 4 + 1] = dst[x * 4 + 2] = curr[x * 2 + 0];
        dst[x * 4 + 3] = curr[x * 2 + 1];
      } else {
        dst[x * 4 + 0] = dst[x * 4 + 1] = dst[x * 4 + 2] = curr[x];
        dst[x * 4 + 3] = 255;
      }
    }
    std::swap(prev, curr);
  }

  *outW = static_cast<int>(width);
  *outH = static_cast<int>(height);
  return true;
}

}  // namespace pp
