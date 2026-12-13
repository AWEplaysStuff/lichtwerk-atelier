#pragma once
// Bewegungsunschaerfe wie eine Kinokamera (Claude).
// Handys belichten im Hellen extrem kurz (z. B. 1/2000 s) -> Bewegung wirkt hart und ruckelig.
// Eine Filmkamera mit 180-Grad-Shutter bei 24 fps belichtet jedes Bild 1/48 s.
// Vorgehen: optischer Fluss (Lucas-Kanade, Bildpyramide) zu Vor- und Folgebild -> Geschwindigkeit pro
// Pixel -> das Bild wird entlang dieser Bahn ueber die Belichtungszeit integriert (wie der offene Shutter).
// Reine Funktion: bekommt drei Bilder, schreibt das Ergebnis. Das Holen der Nachbarbilder macht der Host.
#include <dispatch/dispatch.h>
#include <cmath>
#include <vector>

namespace motion {
using C = float __attribute__((ext_vector_type(3)));

struct Params {
  float shutter = 180;   // Shutter-Winkel in Grad (0 = aus, 180 = Kino, 360 = maximal weich)
  float filmFps = 24;    // Bezugs-Bildrate des Shutters
  float clipFps = 60;    // Bildrate des Clips (Abstand der Nachbarbilder)
};

template <class F> inline void rows(int n, F f) {
  dispatch_apply(n, DISPATCH_APPLY_AUTO, ^(size_t i) { f(int(i)); });
}

struct Gray { int w = 0, h = 0; std::vector<float> v; float at(float x, float y) const; };
inline float Gray::at(float x, float y) const {
  x = fminf(fmaxf(x, 0), w - 1.001f); y = fminf(fmaxf(y, 0), h - 1.001f);
  int i = int(x), j = int(y); float fx = x - i, fy = y - j;
  const float *p = &v[j * w + i];
  return (p[0] * (1 - fx) + p[1] * fx) * (1 - fy) + (p[w] * (1 - fx) + p[w + 1] * fx) * fy;
}
// Helligkeit, auf 1/f verkleinert (Box), als Grundlage der Flussberechnung
inline Gray luma(const std::vector<C> &c, int w, int h, int f) {
  Gray g; g.w = w / f; g.h = h / f; g.v.resize(g.w * g.h);
  rows(g.h, [&](int j) {
    for (int i = 0; i < g.w; i++) {
      float s = 0;
      for (int y = 0; y < f; y++) for (int x = 0; x < f; x++) { C p = c[(j * f + y) * w + i * f + x]; s += .2126f * p.x + .7152f * p.y + .0722f * p.z; }
      g.v[j * g.w + i] = sqrtf(fmaxf(s / (f * f), 0));  // Wurzel: gleichmaessiger in Schatten und Lichtern
    }
  });
  return g;
}
inline Gray half(const Gray &a) {
  Gray g; g.w = a.w / 2; g.h = a.h / 2; g.v.resize(g.w * g.h);
  rows(g.h, [&](int j) { for (int i = 0; i < g.w; i++) { const float *p = &a.v[2 * j * a.w + 2 * i]; g.v[j * g.w + i] = .25f * (p[0] + p[1] + p[a.w] + p[a.w + 1]); } });
  return g;
}
struct Flow { int w = 0, h = 0; std::vector<float> u, v, conf; };  // conf: Struktur im Fenster (0 = flach, Fluss unsicher)

// Pyramiden-Lucas-Kanade: Fluss von a nach b (wohin bewegt sich der Inhalt von a in b)
inline Flow flow(const Gray &a0, const Gray &b0, int levels = 6, int iters = 8, int rad = 5) {
  std::vector<Gray> A{a0}, B{b0};
  for (int l = 1; l < levels && A.back().w > 24 && A.back().h > 24; l++) { A.push_back(half(A.back())); B.push_back(half(B.back())); }
  Flow F; F.w = A.back().w; F.h = A.back().h; F.u.assign(F.w * F.h, 0); F.v.assign(F.w * F.h, 0);
  for (int l = int(A.size()) - 1; l >= 0; l--) {
    const Gray &a = A[l], &b = B[l];
    if (F.w != a.w) {  // Fluss aufs feinere Niveau hochziehen
      Flow G; G.w = a.w; G.h = a.h; G.u.resize(a.w * a.h); G.v.resize(a.w * a.h);
      for (int j = 0; j < a.h; j++) for (int i = 0; i < a.w; i++) {
        int si = std::min(i / 2, F.w - 1), sj = std::min(j / 2, F.h - 1);
        G.u[j * a.w + i] = 2 * F.u[sj * F.w + si]; G.v[j * a.w + i] = 2 * F.v[sj * F.w + si];
      }
      F = G;
    }
    // Allocate before dispatch. Concurrent resize invalidates other rows.
    if (l == 0) F.conf.resize(a.w * a.h);
    // Gradienten von a
    std::vector<float> gx(a.w * a.h), gy(a.w * a.h);
    rows(a.h, [&](int j) { for (int i = 0; i < a.w; i++) { gx[j * a.w + i] = .5f * (a.at(i + 1, j) - a.at(i - 1, j)); gy[j * a.w + i] = .5f * (a.at(i, j + 1) - a.at(i, j - 1)); } });
    rows(a.h, [&](int j) {
      for (int i = 0; i < a.w; i++) {
        float sxx = 0, sxy = 0, syy = 0;
        for (int y = -rad; y <= rad; y++) for (int x = -rad; x <= rad; x++) {
          int xi = std::min(std::max(i + x, 0), a.w - 1), yj = std::min(std::max(j + y, 0), a.h - 1);
          float px = gx[yj * a.w + xi], py = gy[yj * a.w + xi];
          sxx += px * px; sxy += px * py; syy += py * py;
        }
        float reg = 1e-4f * (2 * rad + 1) * (2 * rad + 1), det = (sxx + reg) * (syy + reg) - sxy * sxy;
        if (l == 0) {  // kleinerer Eigenwert der Strukturmatrix = wie gut der Fluss bestimmt ist
          float tr = .5f * (sxx + syy), mn = tr - sqrtf(fmaxf(tr * tr - (sxx * syy - sxy * sxy), 0));
          F.conf[j * a.w + i] = mn / (mn + 4 * reg);
        }
        float &u = F.u[j * a.w + i], &v = F.v[j * a.w + i];
        for (int it = 0; it < iters; it++) {
          float bx = 0, by = 0;
          for (int y = -rad; y <= rad; y++) for (int x = -rad; x <= rad; x++) {
            int xi = std::min(std::max(i + x, 0), a.w - 1), yj = std::min(std::max(j + y, 0), a.h - 1);
            float d = b.at(xi + u, yj + v) - a.v[yj * a.w + xi];
            bx += gx[yj * a.w + xi] * d; by += gy[yj * a.w + xi] * d;
          }
          float du = -((syy + reg) * bx - sxy * by) / det, dv = -((sxx + reg) * by - sxy * bx) / det;
          u += fminf(fmaxf(du, -2), 2); v += fminf(fmaxf(dv, -2), 2);
          if (fabsf(du) + fabsf(dv) < .01f) break;
        }
      }
    });
  }
  return F;
}

// Geschwindigkeit (Pixel pro Clip-Bild, volle Aufloesung) aus Vor- und Folgebild, geglaettet
inline Flow velocity(const std::vector<C> &prev, const std::vector<C> &cur, const std::vector<C> &next, int w, int h) {
  int f = std::max(1, h / 270);  // Fluss bei ~270 Zeilen: schnell und stabil
  Gray p = luma(prev, w, h, f), c = luma(cur, w, h, f), n = luma(next, w, h, f);
  Flow a = flow(c, n), b = flow(c, p);
  Flow v; v.w = a.w; v.h = a.h; v.u.resize(a.u.size()); v.v.resize(a.v.size());
  for (size_t i = 0; i < a.u.size(); i++) {
    // zentrale Differenz; wenn eine Seite verdeckt/unsicher ist, gewinnt die kleinere (konservativ)
    float u1 = a.u[i], u2 = -b.u[i], v1 = a.v[i], v2 = -b.v[i];
    bool agree = fabsf(u1 - u2) + fabsf(v1 - v2) < 1.5f + .3f * (fabsf(u1) + fabsf(v1));
    float uu = agree ? .5f * (u1 + u2) : (u1 * u1 + v1 * v1 < u2 * u2 + v2 * v2 ? u1 : u2);
    float vv = agree ? .5f * (v1 + v2) : (u1 * u1 + v1 * v1 < u2 * u2 + v2 * v2 ? v1 : v2);
    v.u[i] = uu * f; v.v[i] = vv * f;
  }
  // Flaechen ohne Struktur (Nebel, glatter Schnee) erben die Bewegung ihrer strukturierten Umgebung:
  // gewichtetes Mittel in grossem Fenster, Gewicht = Sicherheit. Danach leicht glaetten.
  std::vector<float> &cf = a.conf;
  auto boxW = [&](const std::vector<float> &q, int r) {  // gewichtete Box-Unschaerfe, getrennt x/y
    std::vector<float> t(q.size()), o(q.size());
    rows(v.h, [&](int j) { float acc = 0; int n = 0; for (int i = -r; i < v.w + r; i++) { if (i + r < v.w) { acc += q[j * v.w + i + r]; n++; } if (i - r - 1 >= 0) { acc -= q[j * v.w + i - r - 1]; n--; } if (i >= 0 && i < v.w) t[j * v.w + i] = acc / n; } });
    rows(v.w, [&](int i) { float acc = 0; int n = 0; for (int j = -r; j < v.h + r; j++) { if (j + r < v.h) { acc += t[(j + r) * v.w + i]; n++; } if (j - r - 1 >= 0) { acc -= t[(j - r - 1) * v.w + i]; n--; } if (j >= 0 && j < v.h) o[j * v.w + i] = acc / n; } });
    return o;
  };
  std::vector<float> wu(v.u.size()), wv(v.u.size());
  for (size_t i = 0; i < v.u.size(); i++) { wu[i] = v.u[i] * cf[i]; wv[i] = v.v[i] * cf[i]; }
  int R = std::max(4, v.h / 12);
  auto W = boxW(cf, R), U = boxW(wu, R), Vv = boxW(wv, R);
  Flow s = v;
  for (size_t i = 0; i < v.u.size(); i++) {
    float gu = U[i] / fmaxf(W[i], 1e-6f), gv = Vv[i] / fmaxf(W[i], 1e-6f);
    s.u[i] = cf[i] * v.u[i] + (1 - cf[i]) * gu; s.v[i] = cf[i] * v.v[i] + (1 - cf[i]) * gv;
  }
  s.u = boxW(s.u, 2); s.v = boxW(s.v, 2);
  return s;
}

inline C sample(const std::vector<C> &c, int w, int h, float x, float y) {
  x = fminf(fmaxf(x, 0), w - 1.001f); y = fminf(fmaxf(y, 0), h - 1.001f);
  int i = int(x), j = int(y); float fx = x - i, fy = y - j;
  const C *p = &c[j * w + i];
  return (p[0] * (1 - fx) + p[1] * fx) * (1 - fy) + (p[w] * (1 - fx) + p[w + 1] * fx) * fy;
}

// Ergebnis in out (darf nicht cur sein). Mittelung in linearem Licht (Gamma 2.4), wie Licht auf dem Film.
inline void blur(const std::vector<C> &prev, const std::vector<C> &cur, const std::vector<C> &next,
                 int w, int h, const Params &p, std::vector<C> &out) {
  out = cur;
  float span = p.shutter / 360.f / p.filmFps * p.clipFps;  // Belichtung in Clip-Bildern (180 Grad, 24 -> 60: 1.25)
  if (span <= 0) return;
  Flow v = velocity(prev, cur, next, w, h);
  std::vector<C> lin(cur.size());  // lineares Licht einmal vorab statt pro Abtastung
  rows(h, [&](int j) { for (int i = j * w; i < (j + 1) * w; i++) { C c = cur[i]; lin[i] = C{powf(fmaxf(c.x, 0), 2.4f), powf(fmaxf(c.y, 0), 2.4f), powf(fmaxf(c.z, 0), 2.4f)}; } });
  float sx = float(v.w) / w, sy = float(v.h) / h;
  rows(h, [&](int j) {
    for (int i = 0; i < w; i++) {
      // Fluss bilinear auf volle Aufloesung
      float fx = fminf((i + .5f) * sx - .5f, v.w - 1.001f), fy = fminf((j + .5f) * sy - .5f, v.h - 1.001f);
      fx = fmaxf(fx, 0); fy = fmaxf(fy, 0);
      int a = int(fx), b = int(fy); float tx = fx - a, ty = fy - b;
      auto bil = [&](const std::vector<float> &q) {
        const float *r = &q[b * v.w + a];
        return (r[0] * (1 - tx) + r[1] * tx) * (1 - ty) + (r[v.w] * (1 - tx) + r[v.w + 1] * tx) * ty;
      };
      float du = bil(v.u) * span, dv = bil(v.v) * span, len = sqrtf(du * du + dv * dv);
      if (len < .35f) continue;  // praktisch still: unveraendert
      int taps = std::min(64, std::max(4, int(len)));
      C acc = {0, 0, 0};
      for (int k = 0; k < taps; k++) {
        float t = (k + .5f) / taps - .5f;  // Shutter mittig um den Bildzeitpunkt
        acc += sample(lin, w, h, i + du * t, j + dv * t);
      }
      acc /= float(taps);
      out[j * w + i] = C{powf(acc.x, 1 / 2.4f), powf(acc.y, 1 / 2.4f), powf(acc.z, 1 / 2.4f)};
    }
  });
}
}  // namespace motion
