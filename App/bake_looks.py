# Backt alle Looks als 33er-Cube (Rec.709 -> Rec.709) + looks.json fuer die Mac-App.
# Stimmungen: Farbteil aus Tools/moods.py (Glow/Vignette/Korn macht die App raeumlich selbst).
# Filme: spektrafilm-Cubes aus Showcase/Film-LUTs, mit -0.75 Blende vorab (wie im Showcase).
import os, sys, json, glob, importlib.util, numpy as np
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
sp = importlib.util.spec_from_file_location('moods', root + '/Tools/moods.py')
m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
N = 33
g = np.linspace(0, 1, N, dtype=np.float32)
b, gg, r = np.meshgrid(g, g, g, indexing='ij')          # r laeuft am schnellsten
lattice = np.stack([r, gg, b], -1).reshape(N * N, N, 3)
def write(name, a):
    with open(f'{here}/Looks/{name}.cube', 'w') as f:
        f.write(f'LUT_3D_SIZE {N}\n')
        np.savetxt(f, np.clip(a.reshape(-1, 3), 0, 1), fmt='%.6f')
def read(p):
    L = [l.split() for l in open(p) if l.strip() and l.strip()[0] in '0123456789.-']
    n = round(len(L) ** (1 / 3)); return np.array(L, np.float32).reshape(n, n, n, 3)
from scipy.ndimage import map_coordinates
def sample(lut, img):
    n = lut.shape[0]; c = np.clip(img, 0, 1) * (n - 1); co = [c[..., 2].ravel(), c[..., 1].ravel(), c[..., 0].ravel()]
    return np.stack([map_coordinates(lut[..., k], co, order=1).reshape(img.shape[:2]) for k in range(3)], -1)
looks = []
for name, p in m.MOODS.items():
    q = {k: v for k, v in p.items() if k not in ('glow', 'vignette', 'grain')}
    slug = 'mood_' + name.lower().replace(' & ', '_').replace(' ', '_')
    write(slug, m.look(lattice.astype(np.float64), q))
    looks.append(dict(file=slug, name=name, group='Stimmung', desc=p['desc'], amount=80,
                      grain=round(p.get('grain', 0) * .5, 2), vignette=p.get('vignette', 0), glow=p.get('glow', 0)))
FILMS = {'portra400': 'Portra 400', 'gold200': 'Gold 200', 'ektar100': 'Ektar 100', 'ultramax400': 'Ultramax 400',
         'portra800': 'Portra 800 +2', 'pro400h': 'Fuji Pro 400H', 'c200': 'Fuji C200',
         'vision3500t': 'Vision3 500T', 'vision3250d': 'Vision3 250D', 'vision350d': 'Vision3 50D'}
for p in sorted(glob.glob(root + '/Showcase/Film-LUTs/*/*.cube')):
    key = next(k for k in FILMS if k in os.path.basename(p))
    pre = (lattice ** 2.4 * .6) ** (1 / 2.4)
    write('film_' + key, sample(read(p), pre))
    looks.append(dict(file='film_' + key, name=FILMS[key], group='Film', desc='Echte Filmsimulation (spektrafilm).',
                      amount=50, grain=.35, vignette=.15, glow=.35))
order = {k: i for i, k in enumerate(FILMS)}
looks.sort(key=lambda l: (l['group'] != 'Stimmung', order.get(l['file'][5:], 0)))
json.dump(looks, open(here + '/Looks/looks.json', 'w'), ensure_ascii=False, indent=1)
print(len(looks), 'Looks')
