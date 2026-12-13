#pragma once
#include "film.h"
#include "motion.h"
#include <algorithm>
#include <cmath>
#include <dispatch/dispatch.h>
#include <sstream>
#include <vector>
using namespace std;
using C = float __attribute__((ext_vector_type(3)));
using Frame = vector<C>;
extern "C" const float tables[];
inline float sat(float x) { return clamp(x, 0.f, 1.f); }
inline float yof(C x) { return .2126f * x.r + .7152f * x.g + .0722f * x.b; }
inline float hi(C x) { return max(x.r, max(x.g, x.b)); }
inline float lo(C x) { return min(x.r, min(x.g, x.b)); }
inline float smooth(float x) {
  x = sat(x);
  return x * x * (3 - 2 * x);
}
inline C mix(C a, C b, float t) { return a + (b - a) * t; }
inline C rgb(float x) { return C{x, x, x}; }
inline C limit(C x) { return C{sat(x.r), sat(x.g), sat(x.b)}; }
inline C gamut(C c) {
  float y = sat(yof(c));
  C d = c - y;
  float k = max(hi(d) / max(.0001f, 1 - y), -lo(d) / max(.0001f, y));
  return k < .9f ? c : rgb(y) + d * ((1 - .01f / (k - .8f)) / k);
}
inline C sampleTable(C c, int mode) {
  c = limit(c) * 64.f;
  int r = min(63, int(c.r)), g = min(63, int(c.g)), b = min(63, int(c.b));
  const float *p = tables + 3 * (r + 65 * (g + 65 * (b + 65 * mode)));
  auto at = [&](int i) { return C{p[3 * i], p[3 * i + 1], p[3 * i + 2]}; };
  auto row = [&](int i) { return mix(at(i), at(i + 1), c.r - r); };
  return mix(mix(row(0), row(65), c.g - g), mix(row(4225), row(4290), c.g - g),
             c.b - b);
}
inline C base(C c, int mode) {
  return mode == 2 ? limit(c) : sampleTable(c, mode);
}
// Each O+ table is a complete rendering of the same input. Blend parallel
// renderings, never apply another camera transform to the SDR result.
inline C oplus(C input, C ref, int mode, int k) {
  C print =
      limit(sampleTable(mode == 0 ? input : ref, 2 + k + (mode == 0 ? 0 : 6)));
  constexpr float weight[] = {.58f, .77f, .79f, .76f, .74f, .79f};
  C c = mix(ref, print, weight[k]);
  if (k != 0)
    return c;
  // Lift the snowy midtones without flattening the forest or losing cloud
  // detail.
  float y = yof(c), w = smooth((y - .36f) / .46f);
  float lift = y * (1 - y) * (.045f + .34f * smooth((y - .085f) / .49f));
  float neutral = smooth(1.f - (hi(c) - lo(c)) / .16f);
  C d = c - y;
  d *= 1.08f - .29f * w * neutral;
  C winter = {-.015f, .003f, .025f};
  d += winter * (.85f - .54f * w) * smooth(y * 9) * smooth((1 - y) * 6);
  return gamut(rgb(y + lift) + d - yof(d));
}
struct Look {
  const char *title;
  float contrast, density, warm, shadow, light, fade, halo, grain, vig;
};
constexpr Look looks[] = {
    {"01  Winterwald  /  klare Tiefen, heller Schnee", .27, 1.08, -.08, -.19,
     -.03, .004, .12, .08, -.07},
    {"02  Kinosaal  /  tiefe Schatten, warmes Licht", .32, .93, .05, -.36, .29,
     .014, .38, .21, -.19},
    {"03  Honig  /  weich & golden", -.08, .95, .32, .04, .42, .032, .55, .18,
     -.12},
    {"04  Nordsee  /  kühl & gedämpft", .16, .71, -.18, -.42, .06, .021, .17,
     .19, -.12},
    {"05  Porträt  /  sanfte Hauttöne", -.13, .93, .11, -.04, .15, .014, .24,
     .09, -.09},
    {"06  Wald  /  satte Farben, kräftige Tiefen", .27, 1.24, .04, -.15, .22,
     .006, .15, .12, -.11},
    {"07  Neon  /  kühles Blau, rosa Licht", .38, 1.22, -.13, -.51, -.16, .01,
     .58, .21, -.24},
    {"08  Erinnerung  /  verblasst & warm", -.18, .73, .22, .14, .27, .078, .47,
     .39, -.18},
    {"09  Silber  /  raues Schwarzweiß", .54, 0, 0, 0, 0, .008, .28, .52, -.19},
    {"10  Papier  /  mattes Schwarzweiß", -.08, 0, 0, 0, 0, .065, .21, .23,
     -.09},
    {"11  Nachtfahrt  /  kühle Tiefen, Bernstein", .44, .78, .08, -.61, .53,
     .003, .72, .26, -.27},
    {"12  Neutral  /  nur Umwandlung", 0, 1, 0, 0, 0, 0, 0, 0, 0},
    {"13  Schneeprint  /  heller Schnee, klare Tannen", 0, 1, 0, 0, 0, 0, 0, 0,
     0},
    {"14  Polarnacht  /  tiefes Blau, weiche Lichter", .08, .96, 0, 0, 0, 0,
     .09, .04, -.05},
    {"15  Tagesfilm  /  sattes Grün, feine Kontraste", .06, 1.05, 0, 0, 0, 0,
     .07, .07, -.04},
    {"16  Bernstein  /  warme Haut, sanfte Mitten", -.04, .99, 0, 0, 0, 0, .18,
     .06, -.04},
    {"17  Nadelwald  /  dunkles Grün, gedämpftes Licht", .04, 1, 0, 0, 0, 0, .1,
     .07, -.08},
    {"18  Blaustunde  /  kühle Schatten, Lichtschein", .07, 1.02, 0, 0, 0, 0,
     .42, .12, -.1}};
static_assert(sizeof(looks) / sizeof(Look) == 18);
#include "develop.h"
struct Param {
  const char *id, *label;
  float init, min, max;
};
#define PARAMS(X)                                                                             \
  X(amount, "Look (%)", 100, 0, 100)                                                          \
  X(exposure, "Helligkeit (EV)", 0, -3, 3)                                                    \
  X(protect, "Hautfarben schützen (%)", 45, 0, 100)                                           \
  X(match, "Foto-Anteil (%)", 80, 0,                                                          \
    100) X(tone, "Fotokontrast (%)", 65, 0,                                                   \
           100) X(temp, "Kälter / wärmer", 0, -100,                                           \
                  100) X(tint, "Grün / Magenta", 0, -100,                                     \
                         100) X(contrast, "Kontrast", 0, -100,                                \
                                100) X(dens, "Farbdichte", 0, -100, 100)                      \
      X(shadowTint, "Tiefen kühl / warm", 0, -100,                                            \
        100) X(light, "Licht kühl / warm", 0, -100,                                           \
               100) X(black, "Schwarzpunkt", 0, -20, 20)                                      \
          X(white, "Weißpunkt", 0, -20,                                                       \
            20) X(halo, "Halation", 0, -100,                                                  \
                  100) X(radius, "Radius bei 1080p", 9, 1,                                    \
                         60) X(threshold, "Lichtschwelle (%)", 71, 10,                        \
                               99) X(hue, "Rot / Gold", 28, 0, 100)                           \
              X(chroma, "Leuchtfarbe (%)", 88, 0, 100) X(                                     \
                  grain, "Korn",                                                              \
                  0, -100,                                                                    \
                  100) X(size, "Korngröße", 1, 1,                                             \
                         5) X(color, "Kornfarbe (%)", 12, 0,                                  \
                              100) X(soft, "Diffusion (%)", 0, 0, 100)                        \
                  X(edge, "Kanten (%)", 0, 0, 100) X(                                         \
                      vig, "Rand dunkel / Spot hell", 0, -100,                                \
                      100) X(rad, "Ausdehnung (%)", 85, 15,                                   \
                             160) X(cx, "Mitte X (%)", 50, 0, 100)                            \
                      X(cy, "Mitte Y (%)", 50, 0, 100) X(range, "Farbbereich", 30, 4, 100) X( \
                          unify,                                                              \
                          "Hautton angleichen (%)",                                           \
                          0, 0,                                                               \
                          100) X(satY0, "Sättigung · Tiefen", 0, -100,                        \
                                 100) X(satY1, "Sättigung · Mitten", 0, -100, 100)            \
                          X(satY2, "Sättigung · Lichter", 0, -100, 100) X(                    \
                              lumY0,                                                          \
                              "Licht · Tiefen",                                               \
                              0, -100,                                                        \
                              100) X(lumY1, "Licht · Mitten", 0, -100,                        \
                                     100) X(lumY2, "Licht · Lichter", 0, -100, 100)           \
                              X(satC0, "Farbdichte · Grau", 0, -100, 100) X(                  \
                                  satC1,                                                      \
                                  "Farbdichte · Pastell",                                     \
                                  0, -100,                                                    \
                                  100) X(satC2, "Farbdichte · Bunt", 0, -100,                 \
                                         100) X(hueShift0, "Farbton · Rot", 0, -100, 100)     \
                                  X(hueShift1, "Farbton · Gelb", 0, -100, 100) X(             \
                                      hueShift2,                                              \
                                      "Farbton · Grün",                                       \
                                      0, -100,                                                \
                                      100) X(hueShift3, "Farbton · Cyan", 0, -100,            \
                                             100)                                             \
                                      X(hueShift4, "Farbton · Blau", 0, -100, 100) X(         \
                                          hueShift5,                                          \
                                          "Farbton · Magenta",                                \
                                          0, -100,                                            \
                                          100) X(dHue0, "Dichte · Rot", 0,                    \
                                                 -100,                                        \
                                                 100)                                         \
                                          X(dHue1, "Dichte · Gelb", 0, -100,                  \
                                            100) X(dHue2, "Dichte · Grün", 0,                 \
                                                   -100,                                      \
                                                   100)                                       \
                                              X(                                              \
                                                  dHue3,                                      \
                                                  "Dichte · Cyan",                            \
                                                  0, -100,                                    \
                                                  100) X(dHue4, "Dichte · Blau",              \
                                                         0,                                   \
                                                         -100, 100)                           \
                                                  X(                                          \
                                                      dHue5, "Dichte · Magenta",              \
                                                      0, -100,                                \
                                                      100) X(lHue0,                           \
                                                             "Licht · Rot",                   \
                                                             0,                               \
                                                             -100, 100)                       \
                                                      X(lHue1, "Licht · Gelb",                \
                                                        0, -100,                              \
                                                        100) X(lHue2,                         \
                                                               "Licht · "                     \
                                                               "Grün",                        \
                                                               0, -100,                       \
                                                               100)                           \
                                                          X(lHue3,                            \
                                                            "Licht · Cyan",                   \
                                                            0, -100, 100)                     \
                                                              X(lHue4,                        \
                                                                "Licht · "                    \
                                                                "Blau",                       \
                                                                0, -100, 100)                 \
                                                                  X(lHue5,                    \
                                                                    "Licht · "                \
                                                                    "Magenta",                \
                                                                    0, -100,                  \
                                                                    100)
#define ENUM(id, l, d, m, M) id,
enum Key { PARAMS(ENUM) printFilm, filmRoll, filmInter, gateWeave, densityFlicker, weaveOn, flickerOn, shutterAngle, countKeys };
#define P(id, l, d, m, M) {#id, l, d, m, M},
constexpr Param params[] = {PARAMS(P) {"printFilm","Filmtextur für Klassiker",0,0,1},
  {"filmRoll","Film-Lichter",0,0,100},
  {"filmInter","Entwicklereffekt",0,0,100},
  {"gateWeave","Bildstand",0,0,100},
  {"densityFlicker","Dichte-Flackern",0,0,100},
  {"weaveOn","Bildstand ein",0,0,1},
  {"flickerOn","Flackern ein",0,0,1},
  {"shutterAngle","Shutter in Grad",0,0,360}};
static_assert(sizeof(params)/sizeof(Param)==countKeys);
struct Stats {
  float q[5] = {}, a[3] = {}, b[3] = {}, s = 0;
  Stats() = default;
  Stats(const Frame &f) {
    vector<float> ys;
    float weights[3] = {};
    for (C c : f) {
      float y = yof(c);
      if (y < .012 || y > .992)
        continue;
      ys.push_back(y);
      s += hi(c) - lo(c);
      for (int j = 0; j < 3; j++) {
        float w = sat(1 - fabsf(y * 2 - j));
        weights[j] += w;
        a[j] += w * (c.r - y);
        b[j] += w * (c.b - y);
      }
    }
    if (ys.empty())
      return;
    sort(ys.begin(), ys.end());
    s /= ys.size();
    for (int j = 0; j < 3; j++) {
      a[j] /= max(1.f, weights[j]);
      b[j] /= max(1.f, weights[j]);
    }
    for (int j = 0; j < 5; j++)
      q[j] = ys[int((ys.size() - 1) * (.04 + .23 * j))];
  }
};
struct Fit {
  Stats src, dst;
  bool active = false;
  string encode() {
    ostringstream o;
    for (auto p : {src, dst}) {
      for (auto v : p.q)
        o << v << " ";
      for (auto v : p.a)
        o << v << " ";
      for (auto v : p.b)
        o << v << " ";
      o << p.s << " ";
    }
    return o.str();
  }
  void decode(string str) {
    istringstream i(str);
    for (auto p : {&src, &dst}) {
      for (auto &v : p->q)
        i >> v;
      for (auto &v : p->a)
        i >> v;
      for (auto &v : p->b)
        i >> v;
      i >> p->s;
    }
    active = bool(i);
  }
  C apply(C c, float tone, bool layered = false) const {
    float y = yof(c), target = 0, prev = 0, z = 0;
    for (int k = 0; k < 6; k++) {
      float x = k == 5 ? 1 : src.q[k], v = k == 5 ? 1 : dst.q[k];
      target += (v - z) * sat((y - prev) / max(.0001f, x - prev));
      prev = x;
      z = v;
    }
    float r = 0, b = 0;
    for (int j = 0; j < 3; j++) {
      float w = sat(1 - fabsf(y * 2 - j));
      r += w * (dst.a[j] - src.a[j]);
      b += w * (dst.b[j] - src.b[j]);
    }
    if (layered) {
      // Remove part of the common cast, preserving differences between
      // shadows and highlights. Avoid dyeing whites and saturated objects.
      float weight = smooth((1-y)*4)*smooth(y*6) *
                     (1-.7f*smooth((hi(c)-lo(c))*3));
      r = (r - .60f*(dst.a[1]-src.a[1])) * weight;
      b = (b - .60f*(dst.b[1]-src.b[1])) * weight;
    }
    C bias = {clamp(r, -.12f, .12f), 0, clamp(b, -.12f, .12f)};
    bias.g = -yof(bias) / .7152f;
    return gamut(rgb(y + tone * clamp(target - y, -.24f, .24f)) +
                 (c - y) *
                     clamp((dst.s + .022f) / (src.s + .022f), .1f, 1.85f) +
                 bias * sat(6 * y * (1 - y)));
  }
};
struct Grade {
  int mode = 0, index = 0, view = 0;
  // Keep the first 18 OFX choices stable for existing Resolve projects.
  static constexpr int count = std::size(looks);
  bool original = false;
  int choice() const { return index + (original ? 0 : count); }
  void select(int value) {
    original = value < count;
    index = clamp(value, 0, 2 * count - 1) % count;
  }
  Look preset() const {
    Look l = looks[index];
    if (!original) {
      l.halo *= .24f;
      l.grain *= .58f;
      l.vig *= .74f;
    }
    return l;
  }
  float p[countKeys];
  Fit fit;
  Grade() {
    for (int i = 0; i < countKeys; i++)
      p[i] = params[i].init;
  }
  bool advanced = false;
  void prepare() {
    advanced = any_of(p + satY0, p + printFilm, [](float x) { return x != 0; });
  }
  C map(C input) const {
    C raw = base(input, mode);
    auto l = looks[index];
    float t = p[amount] * .01f;
    C anchor = raw;
    if (original && index >= 12)
      raw = mix(raw, oplus(input, raw, mode, index - 12), t);
    float y = yof(raw), e = exp2f(p[exposure] * .5f);
    C c = raw * (e / (1 + y * (e - 1)));
    y = yof(c);
    float envelope = 4 * y * (1 - y);
    c += envelope * (C{.09f, .012f, -.11f} * (p[temp] * .01f) +
                     C{.04f, -.055f, .05f} * (p[tint] * .01f));
    float dr = c.r - c.g, dg = c.g - c.b;
    float mask = smooth((dr + .01f) * 18) * smooth((dg + .015f) * 19) *
                 smooth(1 - fabsf(dr - 1.42f * dg) / (.006f * p[range])) *
                 smooth(y * 6);
    if (!original)
      mask *= smooth((hi(anchor)-lo(anchor)) * 14);
    if (view == 3)
      return rgb(mask);
    if (!original && index != 11 && t > 0) {
      C stock = c;
      if (index >= 12) {
        C alt = oplus(input, anchor, mode, index - 12);
        stock += (alt-anchor)*.46f;
      }
      c = mix(c, develop::print(stock,index,mask),t);
      y = sat(yof(c));
      envelope = 4*y*(1-y);
      l = looks[11]; // manual controls act on the developed image
    }
    float m = y + (original && index == 0 ? .045f * t * envelope : 0.f) +
              (y - .5f) * envelope * (l.contrast * t + p[contrast] * .008f);
    C d = c - yof(c);
    float density = max(0.f, 1 + (l.density - 1) * t + p[dens] * .01f);
    if (density > 1)
      density = 1 + (density - 1) * sat(1 - (hi(c) - lo(c)));
    if (advanced) {
      auto curve = [&](int k, float u) {
        return .01f * ((1 - u) * (1 - u) * p[k] + 2 * u * (1 - u) * p[k + 1] +
                       u * u * p[k + 2]);
      };
      float span = hi(c) - lo(c);
      density *= max(0.f, 1 + curve(satY0, sat(y))) *
                 max(0.f, 1 + curve(satC0, sat(span * 1.6f)));
      m += .32f * envelope * curve(lumY0, sat(y));
      if (span > .0001f) {
        float h = hi(c) == c.r   ? (c.g - c.b) / span
                  : hi(c) == c.g ? 2 + (c.b - c.r) / span
                                 : 4 + (c.r - c.g) / span;
        if (h < 0)
          h += 6;
        int i = min(5, int(h));
        float u = smooth(h - i);
        auto wheel = [&](int k) {
          return .01f * ((1 - u) * p[k + i] + u * p[k + (i + 1) % 6]);
        };
        float angle = .52f * wheel(hueShift0);
        C axis = {d.b - d.g, d.r - d.b, d.g - d.r};
        d = d * cosf(angle) + axis * (.57735f * sinf(angle));
        d -= yof(d);
        density *= 1 + wheel(dHue0);
        m += .22f * wheel(lHue0) * smooth(span * 4) * envelope;
      }
    }
    C result = rgb(m) + d * density;
    float warm = l.warm * t +
                 (l.shadow * t + p[shadowTint] * .01f) * (1 - y) * (1 - y) * 2 +
                 (l.light * t + p[light] * .01f) * y * y * 2;
    result += envelope * warm * C{.104f, .012f, -.114f};
    if (original && index == 6)
      result += envelope * t * C{.045f, -.028f, .055f};
    result += (l.fade * t + p[black] * .01f) * (1 - m) + p[white] * .01f * m;
    if (fit.active) {
      C matched = original ? fit.apply(c, p[tone] * .01f)
                           : fit.apply(limit(result), p[tone] * .01f, true);
      result = mix(result, matched, p[match] * .01f);
    }
    if (!original && (looks[index].density > 0 || fit.active))
      result = mix(result, anchor + (yof(result)-yof(anchor)),mask*p[protect]*.01f);
    if (original && (l.density > 0 || fit.active))
      result = mix(result,
                   index >= 12 ? anchor + (yof(result) - yof(anchor))
                               : c + (yof(result) - yof(c)),
                   mask * p[protect] * .01f);
    C skin = {.58f, .44f, .34f};
    result = mix(result, rgb(yof(result)) + (skin - yof(skin)) * envelope,
                 mask * p[unify] * .01f);
    return limit(gamut(result));
  }
};
template <class F> void parallel(int n, F f) {
  dispatch_apply(n, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0),
                 ^(size_t i) {
                   f(int(i));
                 });
}
inline float noise(unsigned x) {
  x ^= x >> 16;
  x *= 0x7feb352d;
  x ^= x >> 15;
  x *= 0x846ca68b;
  x ^= x >> 16;
  return x * 2.3283064e-10f - .5f;
}
struct Neighbors {
  // Adjacent frames are already mapped with the current grade.
  Frame prev, next;
  float fps=0;
};
inline int shutterDegrees(float value){return 90*clamp(int(roundf(value/90)),0,4);}
inline Frame process(const Frame &input, int w, int h, const Grade &g,
                     int time, const Neighbors *adj=nullptr) {
  Frame f(w * h);
  auto &p = g.p;
  auto l = g.preset();
  float t = p[amount] * .01f;
  float glow = sat(l.halo * t + p[halo] * .01f),
        dust = sat(l.grain * t + p[grain] * .01f),
        v = l.vig * t + p[vig] * .01f;
  float cut = p[threshold] * .01f;
  const bool printTexture = g.index >= 12 || p[printFilm]>=.5f;
  film::Params filmParams;
  filmParams.roll=p[filmRoll]*.01f;
  filmParams.inter=p[filmInter]*.01f;
  filmParams.weave=w>1&&h>1&&p[weaveOn]>=.5f?p[gateWeave]*.01f:0;
  filmParams.flicker=p[flickerOn]>=.5f?p[densityFlicker]*.01f:0;
  if (printTexture) {
    filmParams.glow = .16f * glow;
    filmParams.dust = dust;
    filmParams.radius = p[radius];
    filmParams.cut = cut;
    filmParams.hue = .01f * p[hue];
    filmParams.chroma = .01f * p[chroma];
    filmParams.soft = .01f * p[soft];
    filmParams.edge = .01f * p[edge];
    filmParams.size = p[::size];
    filmParams.color = .01f * p[color];
    glow = dust = 0;
  }
  parallel(h, [&](int j) {
    for (int i = j * w; i < (j + 1) * w; i++) {
      f[i] = g.map(input[i]);
    }
  });
  if (g.view == 3)
    return f;
  int degrees=shutterDegrees(p[shutterAngle]);
  if(adj && degrees && g.view<4 && adj->fps>0 && isfinite(adj->fps) &&
     min(w,h)>=max(2,2*(h/270)) &&
     (adj->prev.size()==f.size() || adj->next.size()==f.size())){
    Frame smoothed;
    motion::blur(adj->prev.size()==f.size()?adj->prev:f,f,
                 adj->next.size()==f.size()?adj->next:f,w,h,
                 {float(degrees),24.f,adj->fps},smoothed);
    f.swap(smoothed);
  }
  if (!g.original) {
    if (g.index == 11 && g.fit.active)
      develop::light(f, w, h, develop::stocks[14], p[match] * .01f);
    else
      develop::light(f, w, h, develop::stocks[g.index], t);
  }
  if (g.view < 4 &&
      (filmParams.roll || filmParams.inter || filmParams.weave || filmParams.flicker ||
      filmParams.glow || filmParams.dust || filmParams.soft ||
       filmParams.edge))
    film::apply(f, w, h, filmParams, time, [](int) { return false; });
  vector<float> bloom(glow ? w * h : 0);
  if (glow) {
    parallel(h, [&](int j) {
      for (int i = j * w; i < (j + 1) * w; i++)
        bloom[i] = smooth((yof(f[i]) - cut) / (1 - cut));
    });
    float k = expf(-1.f / max(.5f, p[radius] * h / 1080));
    auto blur = [&](int i, int step, int n) {
      float a = bloom[i];
      for (int j = 0; j < n; j++, i += step) {
        a += (1 - k) * (bloom[i] - a);
        bloom[i] = a;
      }
      i -= step;
      for (int j = 0; j < n; j++, i -= step) {
        a += (1 - k) * (bloom[i] - a);
        bloom[i] = a;
      }
    };
    parallel(h, [&](int j) { blur(j * w, 1, w); });
    parallel(w, [&](int j) { blur(j, w, h); });
  }
  C tinting = mix(rgb(1), C{1, p[hue] * .008f, .06f}, p[chroma] * .01f);
  Frame out(w * h);
  parallel(h, [&](int j) {
    for (int x = 0; x < w; x++) {
      int i = j * w + x;
      C c = f[i];
      float y = yof(c);
      if (g.view == 1 && x < w / 2) {
        out[i] = base(input[i], g.mode);
        continue;
      }
      if (g.view == 2 && x < w / 2) {
        out[i] = input[i];
        continue;
      }
      if (g.view == 4) {
        out[i] = rgb(y);
        continue;
      }
      if (g.view == 5) {
        out[i] = hi(c) > .995f ? rgb(1) : lo(c) < .005f ? rgb(0) : rgb(.45f);
        continue;
      }
      if (!printTexture && (p[soft] || p[edge])) {
        auto lap = [&](int r) {
          return (f[j * w + max(0, x - r)] + f[j * w + min(w - 1, x + r)] +
                  f[max(0, j - r) * w + x] + f[min(h - 1, j + r) * w + x]) *
                     .25f -
                 f[i];
        };
        c += lap(1) * .006f * p[soft] - lap(3) * .003f * p[edge];
      }
      if (glow)
        c += glow * tinting * bloom[i] * .47f * (1 - y) * (1 - y);
      float dx = 2 * (float(x) / w - p[cx] * .01f),
            dy = 2 * (float(j) / h - p[cy] * .01f);
      float rim =
          smooth((sqrtf(dx * dx + dy * dy) - p[rad] * .004f) / (.01f * p[rad]));
      c *= 1 + v * (v < 0 ? rim : 1 - rim) * .55f;
      if (dust) {
        unsigned seed = unsigned(x / p[::size]) +
                        unsigned(j / p[::size]) * 15013u +
                        unsigned(time) * 1234567u;
        C n = mix(rgb(noise(seed)),
                  C{noise(seed + 133u), noise(seed + 321u), noise(seed + 458u)},
                  p[color] * .01f);
        c += n * (dust * .155f * (.16f + 3.36f * y * (1 - y)));
      }
      if (!g.original && t == 1 && l.density == 0 && !g.fit.active &&
          !p[light] && !p[shadowTint] && !p[unify])
        c = rgb(yof(c));
      out[i] = limit(c);
    }
  });
  return out;
}
