#pragma once
#include "ui.h"
#import <Accelerate/Accelerate.h>
#include <memory>
namespace LW {
static Preview reduce(const Preview &s, int size) {
  if (max(s.w, s.h) <= size)
    return s;
  Preview p;
  p.time = s.time;
  float k = float(size) / max(s.w, s.h);
  p.w = max(1, int(roundf(k * s.w)));
  p.h = max(1, int(roundf(k * s.h)));
  p.pixels.resize(p.w * p.h);
  static_assert(sizeof(C) == 4 * sizeof(float));
  vImage_Buffer in = {(void *)s.pixels.data(), size_t(s.h), size_t(s.w),
                      sizeof(C) * s.w},
                out = {p.pixels.data(), size_t(p.h), size_t(p.w),
                       sizeof(C) * p.w};
  if (vImageScale_ARGBFFFF(&in, &out, nullptr, kvImageHighQualityResampling) !=
      kvImageNoError)
    return s;
  return p;
}
// Pack directly into an immutable display buffer. Keep 16-bit channel
// precision.
static NSImage *display(const Frame &f, int w, int h) {
  NSMutableData *data = [NSMutableData dataWithLength:size_t(w) * h * 8];
  auto p = (uint16_t *)data.mutableBytes;
  parallel(h, [&](int j) {
    for (int i = j * w; i < (j + 1) * w; i++) {
      C c = limit(f[i]) * 65535.f + .5f;
      p[4 * i] = c.r;
      p[4 * i + 1] = c.g;
      p[4 * i + 2] = c.b;
      p[4 * i + 3] = 65535;
    }
  });
  auto provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
  auto cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  auto cg = CGImageCreate(w, h, 16, 64, 8 * w, cs,
                          kCGBitmapByteOrder16Host | kCGImageAlphaNoneSkipLast,
                          provider, nullptr, true, kCGRenderingIntentDefault);
  NSImage *result = [[NSImage alloc] initWithCGImage:cg size:NSMakeSize(w, h)];
  CGImageRelease(cg);
  CGColorSpaceRelease(cs);
  CGDataProviderRelease(provider);
  return result;
}
struct Result {
  NSImage *image = nil, *neutral = nil;
  int bins[3][128] = {};
  float dark = 0, hot = 0, bias = 0;
  int mode = 0;
  bool fast = false;
  void render(const Preview &src, Grade v, bool needNeutral) {
    mode = v.mode;
    v.prepare();
    auto f = process(src.pixels, src.w, src.h, v, src.time);
    image = display(f, src.w, src.h);
    int count = 0, samples = 0;
    int step = max(1, int(f.size() / 130000));
    for (size_t i = 0; i < f.size(); i += step) {
      C c = f[i];
      count++;
      for (int j = 0; j < 3; j++)
        bins[j][int(sat(c[j]) * 127)]++;
      dark += hi(c) < .015;
      hot += hi(c) > .99;
      if (yof(c) > .25 && yof(c) < .9 && hi(c) - lo(c) < .13) {
        bias += c.r - c.b;
        samples++;
      }
    }
    dark *= 100.f / count;
    hot *= 100.f / count;
    bias = samples < 50 ? 2 : bias / samples;
    if (needNeutral) {
      parallel(src.h, [&](int y) {
        for (int i = y * src.w; i < (y + 1) * src.w; i++)
          f[i] = base(src.pixels[i], mode);
      });
      neutral = display(f, src.w, src.h);
    }
  }
};
} // namespace LW
