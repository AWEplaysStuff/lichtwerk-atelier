#pragma once
// Film-Textur fuer Lichtwerk (Claude): Halation, Diffusion, Acutance, Korn, Film-Lichter,
// Entwicklereffekt, Bildstand und Flackern. Bewegungsunschaerfe: siehe motion.h.
// Ersetzt den Texturteil in process(). Nutzt dieselben Regler (halo, radius, threshold, hue, chroma,
// soft, edge, grain, size, color). Arbeitet auf dem fertigen Display-Bild (Rec.709 Gamma 2.4),
// holt das Licht aber zurueck in einen Szenen-Raum, damit nur echtes Ueberschusslicht streut:
//  - Halation: nur Licht ueber der Schwelle streut; der Ueberschuss am Ort selbst wird abgezogen,
//    sodass grosse helle Flaechen (Schnee, Himmel) nicht eingefaerbt werden, nur Lichtkanten glimmen.
//  - Korn: interpolierte Zwei-Oktaven-Struktur statt Pixelbloecke, mitteltonbetont, pro Frame neu.
#include <dispatch/dispatch.h>
#include <cmath>
#include <vector>

namespace film {
using C = float __attribute__((ext_vector_type(3)));

struct Params {
  float glow = 0;     // Halation-Staerke 0..1
  float cut = .71f;   // Lichtschwelle als Display-Helligkeit 0.1..0.99
  float radius = 9;   // Radius in Pixeln bei 1080p
  float hue = .28f;   // 0 = rot, 1 = gold
  float chroma = .88f;// Leuchtfarbe 0..1
  float soft = 0;     // Diffusion 0..1
  float edge = 0;     // Acutance 0..1
  float dust = 0;     // Korn 0..1
  float size = 1;     // Korngroesse in Pixeln bei 1080p
  float color = .12f; // Kornfarbe 0..1
  float roll = 0;     // Film-Lichter 0..1: Lichter laufen weich und cremig aus statt digital zu kappen
  float inter = 0;    // Entwicklereffekt 0..1: Farbschichten bremsen sich gegenseitig -> Farbkanten satter
  float weave = 0;    // Bildstand 0..1 (0 = aus): Film steht im Kanal nie ganz still
  float flicker = 0;  // Dichte-Flackern 0..1 (0 = aus): kleinste Belichtungsschwankung pro Bild
};

inline float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
inline float luma(C c) { return .2126f * c.x + .7152f * c.y + .0722f * c.z; }
// Display <-> Szene: Gamma 2.4 und eine weiche Schulter, die Display-Weiss auf ~10x Mittelgrau zurueckholt
inline float toSceneExact(float d) { float l = powf(clamp01(d), 2.4f); return l / (1 - .9f * fminf(l, .999f)); }
// Tabellen statt powf pro Pixel (Fehler < 1/4000, unsichtbar)
struct Tables {
  float sc[4097], di[4097];
  Tables() {
    for (int i = 0; i <= 4096; i++) {
      sc[i] = toSceneExact(i / 4096.f);
      float u = i / 4096.f;  // u = Wurzel(l), l = s / (1 + .9 s) = Display-linear
      di[i] = powf(fminf(u * u, 1.f), 1 / 2.4f);  // Index = Wurzel(u): genau auch in tiefen Schatten
    }
  }
};
inline const Tables &tables() { static const Tables t; return t; }
inline float lerpTab(const float *t, float x) {
  x = fminf(fmaxf(x, 0.f), 1.f) * 4096; int i = int(x); if (i >= 4096) return t[4096];
  return t[i] + (t[i + 1] - t[i]) * (x - i);
}
inline float toScene(float d) { return lerpTab(tables().sc, d); }
inline float toDisplay(float s) { s = fmaxf(s, 0); return lerpTab(tables().di, sqrtf(s / (1 + .9f * s))); }

template <class F> inline void rows(int n, F f) {
  dispatch_apply(n, DISPATCH_APPLY_AUTO, ^(size_t i) { f(int(i)); });
}
// Rekursive Exponential-Unschaerfe, vor- und rueckwaerts, beide Achsen; zweimal = annaehernd Gauss
inline void blur(std::vector<float> &a, int w, int h, float r) {
  float k = expf(-1.f / fmaxf(.5f, r));
  auto run = [&](int i, int step, int n) {
    float v = a[i];
    for (int j = 0; j < n; j++, i += step) a[i] = v += (1 - k) * (a[i] - v);
    i -= step;
    for (int j = 0; j < n; j++, i -= step) a[i] = v += (1 - k) * (a[i] - v);
  };
  // senkrecht: Zeile fuer Zeile ueber Bloecke von 64 Spalten (cache-freundlich statt Spaltensprung)
  auto cols = [&]() {
    int B = 64, nb = (w + B - 1) / B;
    rows(nb, [&](int bi) {
      int x0 = bi * B, x1 = x0 + B < w ? x0 + B : w;
      float v[64];
      for (int x = x0; x < x1; x++) v[x - x0] = a[x];
      for (int j = 0; j < h; j++) { float *r = &a[j * w]; for (int x = x0; x < x1; x++) r[x] = v[x - x0] += (1 - k) * (r[x] - v[x - x0]); }
      for (int x = x0; x < x1; x++) v[x - x0] = a[(h - 1) * w + x];
      for (int j = h - 1; j >= 0; j--) { float *r = &a[j * w]; for (int x = x0; x < x1; x++) r[x] = v[x - x0] += (1 - k) * (r[x] - v[x - x0]); }
    });
  };
  for (int pass = 0; pass < 2; pass++) {
    rows(h, [&](int j) { run(j * w, 1, w); });
    cols();
  }
}

inline float hash(unsigned x) {
  x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
  return x * 2.3283064e-10f - .5f;
}
inline float vnoise(float u, float v, unsigned seed) {
  float fu = floorf(u), fv = floorf(v), tu = u - fu, tv = v - fv;
  unsigned iu = unsigned(int(fu) + 100000), iv = unsigned(int(fv) + 100000);
  auto hv = [&](unsigned a, unsigned b) { return hash(a * 73856093u ^ b * 19349663u ^ seed * 83492791u); };
  tu = tu * tu * (3 - 2 * tu); tv = tv * tv * (3 - 2 * tv);
  float a = hv(iu, iv) + (hv(iu + 1, iv) - hv(iu, iv)) * tu;
  float b = hv(iu, iv + 1) + (hv(iu + 1, iv + 1) - hv(iu, iv + 1)) * tu;
  return a + (b - a) * tv;
}
inline float grainAt(float x, float y, float cell, unsigned seed) {
  return 1.3f * (.7f * vnoise(x / cell, y / cell, seed) + .45f * vnoise(x / (cell * .5f) + 17.3f, y / (cell * .5f) + 5.1f, seed + 7));
}

// ---------------------------------------------------------------------------------------------
// Physikalisches Modell (Farbnegativfilm ohne / mit duenner Lichthofschutzschicht):
//  Belichtung E (szene-linear) -> Halation -> Diffusion -> Korn in Dichte -> zurueck ins Display.
//  Halation: Licht laeuft durch Blau-, Gruen-, Rotschicht, wird am Traeger reflektiert und belichtet
//   von hinten zuerst die ROTE Schicht erneut, abgeschwaecht die gruene; die blaue wird durch den
//   Gelbfilter geschuetzt. Streufunktion = schmaler Kern + breiter Auslaeufer (Traegerdicke).
//   Der Kopierer gleicht gleichmaessige Flaechen neutral ab -> nur die lokale Differenz bleibt:
//   E_c += f_c * (PSF*E_c - E_c). Grosse helle Flaechen bleiben unveraendert, Licht an dunklen
//   Kanten glimmt rot-orange, die Lichtquelle selbst verliert etwas (Energieerhaltung).
//  Korn: jede Farbschicht hat eigene Kristalle (Blau am groebsten). Korn sitzt in der Dichte
//   (log2 E), ist in den Mitteltoenen am staerksten und in Spitzlichtern/tiefen Schatten schwaecher.
//   Gemeinsamer Anteil = Helligkeitskorn, getrennter Anteil = Farbkorn (Regler "Kornfarbe").
// f: Display-Bild, wird ersetzt. keep(i) == true -> Pixel bleibt unberuehrt (z. B. Vergleichshaelfte).
template <class Keep>
inline void apply(std::vector<C> &f, int w, int h, const Params &p, int time, Keep keep) {
  if (p.glow <= 0 && p.soft <= 0 && p.edge <= 0 && p.dust <= 0 && p.roll <= 0 && p.inter <= 0 && p.weave <= 0 && p.flicker <= 0) return;
  const float sc = h / 1080.f;
  const size_t n = f.size();
  std::vector<C> s(n);
  rows(h, [&](int j) {
    for (int i = j * w; i < (j + 1) * w; i++) s[i] = C{toScene(f[i].x), toScene(f[i].y), toScene(f[i].z)};
  });

  // --- Halation: Rueckreflexion vom Traeger, rot stark, gruen schwach, blau keine ---
  std::vector<float> hr, hg, hr2, srcR, srcG;
  if (p.glow > 0) {
    // Lichtschwelle als weiches Knie: nur Licht ab etwa dieser Helligkeit traegt sichtbar bei
    float thr = toScene(p.cut);
    srcR.resize(n); srcG.resize(n);
    rows(h, [&](int j) {
      for (int i = j * w; i < (j + 1) * w; i++) {
        float y = luma(s[i]), k = y > thr * .5f ? fminf((y - thr * .5f) / thr, 1.f) : 0.f;
        k = k * k * (3 - 2 * k);
        srcR[i] = s[i].x * k; srcG[i] = s[i].y * k;
      }
    });
    hr = srcR; hg = srcG; hr2 = srcR;
    float r = fmaxf(p.radius * sc, .5f);
    blur(hr, w, h, r);         // Kern
    blur(hr2, w, h, 3.2f * r); // Auslaeufer (mehrfache Reflexion)
    blur(hg, w, h, .8f * r);   // gruen: kuerzerer Weg, schwaecher
  }
  // Rot-/Gruenanteil der Rueckbelichtung: Regler "Rot / Gold" und "Leuchtfarbe"
  const float fr = 1.1f * p.glow;
  const float fgRatio = (.12f + .5f * p.hue) * p.chroma + (1 - p.chroma) * 1.f;
  const float fbRatio = (1 - p.chroma) * 1.f;  // ohne Leuchtfarbe streut neutral (wie Diffusion)

  // --- Diffusion (Streuung in der Emulsion) + Acutance (Entwicklereffekt an Kanten) ---
  std::vector<float> ys, yb;
  if (p.soft > 0 || p.edge > 0) {
    ys.resize(n);
    rows(h, [&](int j) { for (int i = j * w; i < (j + 1) * w; i++) ys[i] = luma(s[i]); });
    yb = ys;
    blur(yb, w, h, 1.2f * sc);
  }

  // --- Entwicklereffekt (Interimage): verbrauchter Entwickler einer Schicht bremst die Nachbarschichten
  //     in der Umgebung -> Farbabstand zur Umgebung waechst, Farbkanten werden satter, Grau bleibt grau.
  std::vector<float> qr, qb, qrb, qbb;
  if (p.inter > 0) {
    qr.resize(n); qb.resize(n);
    rows(h, [&](int j) {
      for (int i = j * w; i < (j + 1) * w; i++) {
        float g = fmaxf(s[i].y, 1e-4f);
        qr[i] = log2f(fmaxf(s[i].x, 1e-4f) / g); qb[i] = log2f(fmaxf(s[i].z, 1e-4f) / g);
      }
    });
    qrb = qr; qbb = qb;
    blur(qrb, w, h, 6 * sc); blur(qbb, w, h, 6 * sc);
  }
  // Film-Lichter: Schulter der Farbschichten. Jede Schicht saettigt fuer sich -> helle Farben
  // laufen zusammen (cremig, leicht entsaettigt), die Helligkeit selbst bleibt erhalten.
  const float knee = .55f, top = 6.f;  // Szene: Mittelgrau .18, Display-Weiss 10
  auto shoulder = [&](float x) { return x < knee ? x : knee + (x - knee) / (1 + (x - knee) / (top - knee)); };
  // Flackern: langsame + schnelle Anteile, +-0.04 Blenden bei voller Staerke
  const float tf = float(time);
  const float flick = p.flicker > 0 ? exp2f(p.flicker * .05f * (vnoise(tf * .21f, .5f, 911) * 1.6f + hash(unsigned(time) * 2654435761u) * .9f)) : 1.f;

  // Korn: Zellgroesse pro Schicht (Blau groeber), Staerke als Dichteschwankung in Blenden
  const float cell = fmaxf(p.size * sc, .5f);
  const unsigned seed = unsigned(time) * 3u + 1u;
  const float mono = 1 - p.color, chromaMix = p.color;
  const float norm = 1 / sqrtf(mono * mono + chromaMix * chromaMix + 1e-6f);

  rows(h, [&](int j) {
    for (int x = 0; x < w; x++) {
      int i = j * w + x;
      if (keep(i)) continue;
      C l = s[i];
      if (!hr.empty()) {
        float br = .7f * hr[i] + .3f * hr2[i];
        // nur Zugewinn: die Lichtquelle selbst verliert nichts (sie ist schon belichtet), Flaechen bleiben neutral
        float dr = fmaxf(br - srcR[i], 0), dg = fmaxf(hg[i] - srcG[i], 0);
        l.x += fr * dr;
        l.y += fr * fgRatio * .35f * dg;
        l.z += fr * fbRatio * .35f * dg;
      }
      if (!yb.empty()) {
        float yc = fmaxf(ys[i], 1e-5f), b = fmaxf(yb[i], 1e-5f);
        l *= fminf(fmaxf(powf(yc / b, .9f * p.edge), .6f), 1.6f);
        l = l + (l * (b / yc) - l) * (.75f * p.soft);
      }
      l = C{fmaxf(l.x, 0), fmaxf(l.y, 0), fmaxf(l.z, 0)};
      if (!qr.empty()) {
        float k = 1.2f * p.inter, y0 = luma(l);
        l.x *= exp2f(k * (qr[i] - qrb[i])); l.z *= exp2f(k * (qb[i] - qbb[i]));
        l *= y0 / fmaxf(luma(l), 1e-6f);
      }
      if (p.roll > 0) {
        float y0 = luma(l);
        C r = C{shoulder(l.x), shoulder(l.y), shoulder(l.z)};
        r *= y0 / fmaxf(luma(r), 1e-6f);  // nur die Farben laufen zusammen; Helligkeit (Schnee!) bleibt
        l = l + (r - l) * p.roll;
      }
      l *= flick;
      if (p.dust > 0) {
        float fx = float(x), fy = float(j);
        float n0 = grainAt(fx, fy, cell, seed);
        float nr = vnoise(fx / cell, fy / cell, seed + 101), ng = vnoise(fx / cell, fy / cell, seed + 202);
        float nb = vnoise(fx / (cell * 1.4f), fy / (cell * 1.4f), seed + 303);  // Blauschicht groeber
        C nc = C{mono * n0 + chromaMix * 1.6f * nr, mono * n0 + chromaMix * 1.6f * ng, mono * n0 + chromaMix * 1.6f * nb} * norm;
        float e = log2f(fmaxf(luma(l), 1e-4f) / .18f);        // Belichtung in Blenden um Mittelgrau
        float bell = expf(-(e + .3f) * (e + .3f) / (2 * 2.4f * 2.4f));
        C layer = {.9f, .8f, 1.25f};                          // Kornigkeit der Schichten
        C sigma = layer * (p.dust * 1.7f * bell);
        l = C{l.x * exp2f(sigma.x * nc.x), l.y * exp2f(sigma.y * nc.y), l.z * exp2f(sigma.z * nc.z)};
      }
      f[i] = C{toDisplay(l.x), toDisplay(l.y), toDisplay(l.z)};
    }
  });
  // Bildstand: ganzes Bild um Bruchteile eines Pixels versetzt (langsames Pendeln + kleines Zittern)
  if (p.weave > 0) {
    float ax = .45f * sc * p.weave, ay = .6f * sc * p.weave;  // Film wandert eher senkrecht (Perforation)
    float dx = ax * (vnoise(tf * .13f, 3.7f, 421) * 1.4f + hash(unsigned(time) * 747796405u + 1u) * .8f);
    float dy = ay * (vnoise(tf * .11f, 8.1f, 733) * 1.4f + hash(unsigned(time) * 747796405u + 2u) * .8f);
    std::vector<C> o = f;
    rows(h, [&](int j) {
      for (int x = 0; x < w; x++) {
        int i = j * w + x;
        if (keep(i)) continue;
        float sx = fminf(fmaxf(x - dx, 0), w - 1.001f), sy = fminf(fmaxf(j - dy, 0), h - 1.001f);
        int a = int(sx), b = int(sy); float tx = sx - a, ty = sy - b;
        const C *q = &o[b * w + a];
        f[i] = (q[0] * (1 - tx) + q[1] * tx) * (1 - ty) + (q[w] * (1 - tx) + q[w + 1] * tx) * ty;
      }
    });
  }
}
}  // namespace film
