# Prototyp neuer Stimmungs-Looks (Claude). Arbeitet auf dem neutralen Rec.709-Bild aus Lichtwerk
# (Look "12 Neutral" = offizielle OPPO-Umwandlung). Perzeptuell in Oklab:
# Tonkurve auf L, Split-Toning nach Helligkeit, Farbfamilien (Hautton, Gruen, Himmel ...) einzeln
# drehen/saettigen, subtraktive Farbdichte, dazu Glow, Vignette, Korn.
# Nach der Auswahl durch den Nutzer werden die Gewinner nach src/ portiert.
import numpy as np

M1 = np.array([[.4122214708, .5363325363, .0514459929], [.2119034982, .6806995451, .1073969566], [.0883024619, .2817188376, .6299787005]])
M2 = np.array([[.2104542553, .7936177850, -.0040720468], [1.9779984951, -2.4285922050, .4505937099], [.0259040371, .7827717662, -.8086757660]])
M1i, M2i = np.linalg.inv(M1), np.linalg.inv(M2)


def to_lab(d):
    return np.cbrt(np.clip(d, 0, 1) ** 2.4 @ M1.T) @ M2.T


def to_disp(lab):
    lin = (lab @ M2i.T) ** 3 @ M1i.T
    # weiches Gamut-Einfangen: Farbe zur eigenen Helligkeit ziehen statt hart kappen
    y = lin @ np.array([.2126, .7152, .0722])
    lo = lin.min(-1)
    k = np.where(lo < 0, y / np.maximum(y - lo, 1e-6), 1.0)[..., None]
    lin = y[..., None] + (lin - y[..., None]) * np.clip(k, 0, 1)
    return np.clip(lin, 0, 1) ** (1 / 2.4)


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def curve(L, contrast=1.0, pivot=.5, black=0.0, white=1.0, gamma=1.0):
    x = np.clip(L, 0, 1) ** gamma
    lo = pivot * (x / pivot) ** contrast
    hi = 1 - (1 - pivot) * ((1 - x) / (1 - pivot)) ** contrast
    y = np.where(x < pivot, lo, hi)
    return black + (white - black) * y


def hue_win(h, centre, width):
    d = np.angle(np.exp(1j * (h - np.radians(centre))))
    return np.exp(-(d / np.radians(width)) ** 2)


def look(d, p, seed=1):
    lab = to_lab(d)
    L, a, b = lab[..., 0], lab[..., 1], lab[..., 2]
    C, h = np.hypot(a, b), np.arctan2(b, a)
    L0 = L.copy()
    # Farbfamilien: (Mitte Grad, Breite, Drehung Grad, Saettigung)
    for centre, width, rot, sat in p.get('hues', []):
        w = hue_win(h, centre, width) * smooth(C / .03)
        h = h + np.radians(rot) * w
        C = C * (1 + (sat - 1) * w)
    C = C * p.get('chroma', 1.0)
    # weniger Farbe in den Tiefen/Lichtern
    C = C * (1 - p.get('shadow_desat', 0) * (1 - smooth(L / .45))) * (1 - p.get('hi_desat', 0) * smooth((L - .7) / .25))
    L = curve(L * 2 ** (p.get('exposure', 0) / 3), p.get('contrast', 1), p.get('pivot', .5), p.get('black', 0), p.get('white', 1), p.get('gamma', 1))
    # subtraktive Dichte: satte Farben werden tiefer wie auf Film
    L = L - p.get('density', 0) * C
    a, b = C * np.cos(h), C * np.sin(h)
    sh = (1 - smooth(L / .5)) ** 1.5
    hl = smooth((L - .45) / .5)
    sa, sb = p.get('shadow', (0, 0))
    ha, hb = p.get('high', (0, 0))
    a = a + sa * sh + ha * hl
    b = b + sb * sh + hb * hl
    ga, gb = p.get('wash', (0, 0))
    a, b = a + ga, b + gb
    out = to_disp(np.stack([L, a, b], -1))
    H, W = out.shape[:2]
    # Glow: helles Licht strahlt warm in die Umgebung
    if p.get('glow', 0):
        from scipy.ndimage import gaussian_filter
        y = out @ np.array([.2126, .7152, .0722])
        ex = np.clip(y - p.get('glow_cut', .7), 0, 1)[..., None] * np.array(p.get('glow_tint', (1, .75, .5)))
        r = H * .02
        g = np.stack([gaussian_filter(ex[..., c], r) for c in range(3)], -1)
        out = 1 - (1 - out) * (1 - p['glow'] * g)
    if p.get('vignette', 0):
        yy, xx = np.mgrid[0:H, 0:W]
        r = np.hypot((xx - W / 2) / (W / 2), (yy - H / 2) / (H / 2)) / np.sqrt(2)
        out = out * (1 - p['vignette'] * smooth((r - .35) / .65))[..., None]
    if p.get('grain', 0):
        rng = np.random.default_rng(seed)
        n = rng.normal(size=(H, W, 1)) * .7 + rng.normal(size=(H, W, 3)) * .3
        y = out @ np.array([.2126, .7152, .0722])
        out = out + p['grain'] * n * (.25 + 3 * y * (1 - y))[..., None] * .05
    return np.clip(out, 0, 1)


MOODS = {
    'Low Key': dict(
        desc='tiefes Schwarz, nur warme Lichtinseln, alles andere versinkt',
        exposure=-.75, contrast=1.6, pivot=.36, black=.0, white=1.0, chroma=.85, shadow_desat=.6,
        hues=[(55, 30, 0, 1.25), (140, 35, 12, .7), (250, 40, -10, .75)],
        shadow=(-.012, -.018), high=(.012, .03), density=.35, vignette=.5, grain=.5),
    'Goldene Stunde': dict(
        desc='alles in warmes, weiches Abendlicht getaucht',
        exposure=.15, contrast=1.12, pivot=.48, black=.035, white=.985, chroma=1.08,
        hues=[(55, 30, 4, 1.2), (140, 35, -22, .9), (110, 30, -8, 1.15), (250, 35, -18, .75)],
        shadow=(.012, .012), high=(.01, .045), wash=(.004, .012), density=.15, glow=.55, glow_cut=.62, vignette=.25, grain=.3),
    'Stiller Winter': dict(
        desc='kalt, still, blaugrau – die Welt hält den Atem an',
        exposure=-.1, contrast=1.05, pivot=.5, black=.07, white=.93, chroma=.5,
        hues=[(250, 45, -8, 1.4), (55, 30, 0, 1.3)],
        shadow=(-.006, -.032), high=(-.004, -.014), hi_desat=.6, density=.1, vignette=.2, grain=.35),
    '70er Film': dict(
        desc='verblasst, cremige Lichter, olivgrüne Natur, warme Schatten',
        exposure=.05, contrast=1.12, pivot=.5, black=.12, white=.91, gamma=1.05, chroma=.8,
        hues=[(140, 40, -28, .75), (29, 25, 18, 1.1), (250, 40, -35, .55), (200, 35, 0, .7)],
        shadow=(.02, .04), high=(.008, .036), wash=(.002, .008), density=.25, vignette=.3, grain=.8),
    'Teal & Orange': dict(
        desc='Kino-Blockbuster: warme Haut vor kühlem Rest',
        exposure=0, contrast=1.28, pivot=.47, black=.02, white=.99, chroma=1.12,
        hues=[(55, 28, 0, 1.3), (29, 20, 15, 1.1), (110, 30, 20, .6), (140, 40, 40, .7), (264, 40, -22, .8)],
        shadow=(-.026, -.018), high=(.01, .022), density=.25, vignette=.3, grain=.3),
    'Nordic Noir': dict(
        desc='hart, fast farblos, grünlich-kalte Schatten – Krimi',
        exposure=-.35, contrast=1.5, pivot=.45, black=.01, white=.95, chroma=.35,
        hues=[(55, 30, 0, 1.6)],
        shadow=(-.018, .004), high=(-.004, -.006), density=.1, vignette=.45, grain=.55),
    'Bleach Bypass': dict(
        desc='Silber im Film gelassen: rau, metallisch, kraftvoll',
        exposure=-.1, contrast=1.6, pivot=.46, black=.0, white=1.0, chroma=.45,
        shadow=(-.004, -.01), high=(0, .004), density=.0, vignette=.35, grain=.9),
    'Pastell Traum': dict(
        desc='leicht, verträumt, rosa Licht und mintige Schatten',
        exposure=.35, contrast=.82, pivot=.5, black=.13, white=.975, chroma=.85,
        hues=[(140, 40, 30, .8), (29, 30, -20, .9), (250, 40, 15, .8)],
        shadow=(-.016, -.004), high=(.02, .004), glow=.4, glow_cut=.7, glow_tint=(1, .85, .9), vignette=.1, grain=.25),
}
