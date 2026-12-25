#!/usr/bin/env python3
"""Serpulo and Erekir as the game draws them: same hex grid, same terrain noise, same sector places.
Usage: gen_planet.py <Mindustry checkout> <project dir>. Port of PlanetGrid and SerpuloPlanetGenerator (GPL-3.0)."""
import json, math, re, sys, zipfile
from pathlib import Path
from PIL import Image

repo, out = Path(sys.argv[1]), Path(sys.argv[2])

# ---- arc.util.noise.Simplex, 3D
GRAD = [(1,1,0),(-1,1,0),(1,-1,0),(-1,-1,0),(1,0,1),(-1,0,1),(1,0,-1),(-1,0,-1),(0,1,1),(0,-1,1),(0,1,-1),(0,-1,-1)]
def perm(seed, x):
    x = ((x & 255) * 0x45d9f3b) & 0xffffffff
    x = (((x >> 16) ^ x) * (0x45d9f3b + seed)) & 0xffffffff
    return ((x >> 16) ^ x) & 0xff

def raw3d(seed, x, y, z):
    fl = lambda v: int(v) if v > 0 else int(v) - 1
    s = (x + y + z) / 3
    i, j, k = fl(x + s), fl(y + s), fl(z + s)
    t = (i + j + k) / 6
    x0, y0, z0 = x - i + t, y - j + t, z - k + t
    if x0 >= y0:
        a, b = ((1,0,0),(1,1,0)) if y0 >= z0 else ((1,0,0),(1,0,1)) if x0 >= z0 else ((0,0,1),(1,0,1))
    else:
        a, b = ((0,0,1),(0,1,1)) if y0 < z0 else ((0,1,0),(0,1,1)) if x0 < z0 else ((0,1,0),(1,1,0))
    total = 0
    for n, (di, dj, dk) in enumerate(((0,0,0), a, b, (1,1,1))):
        px, py, pz = x0 - di + n / 6, y0 - dj + n / 6, z0 - dk + n / 6
        w = 0.6 - px*px - py*py - pz*pz
        if w > 0:
            g = GRAD[perm(seed, (i & 255) + di + perm(seed, (j & 255) + dj + perm(seed, (k & 255) + dk))) % 12]
            total += w ** 4 * (g[0]*px + g[1]*py + g[2]*pz)
    return 32 * total

def noise3d(seed, octaves, persistence, scale, x, y, z):
    total, freq, amp, top = 0, scale, 1, 0
    for _ in range(octaves):
        total += (raw3d(seed, x*freq, y*freq, z*freq) + 1) / 2 * amp
        freq *= 2; top += amp; amp *= persistence
    return total / top

# ---- PlanetGrid: a subdivided icosahedron
def norm(v):
    d = math.sqrt(sum(c*c for c in v))
    return tuple(c / d for c in v)

X, Z = -0.525731112119133606, -0.850650808352039932
ITILES = [(-X,0,Z),(X,0,Z),(-X,0,-Z),(X,0,-Z),(0,Z,X),(0,Z,-X),(0,-Z,X),(0,-Z,-X),(Z,X,0),(-Z,X,0),(Z,-X,0),(-Z,-X,0)]
ITILESP = [(9,4,1,6,11),(4,8,10,6,0),(11,7,3,5,9),(2,7,10,8,5),(9,5,8,1,0),(2,3,8,4,9),(0,1,10,7,11),
           (11,6,10,3,2),(5,3,10,1,4),(2,5,4,0,11),(3,7,6,1,8),(7,2,9,0,6)]

class Tile:
    def __init__(s, id, n): s.id, s.n, s.tiles, s.corners, s.v = id, n, [None]*n, [None]*n, None
class Corner:
    def __init__(s, id): s.id, s.tiles, s.corners, s.v = id, [None]*3, [None]*3, None

def add_corner(c, t):
    c.v = norm(tuple(sum(a.v[i] for a in t) for i in range(3)))
    for i in range(3):
        t[i].corners[t[i].tiles.index(t[(i + 2) % 3])] = c
        c.tiles[i] = t[i]

def connect(corners):
    for c in corners:
        for k in range(3):
            t = c.tiles[k]
            c.corners[k] = t.corners[(t.corners.index(c) + 1) % t.n]

def grid(size):
    if size == 0:
        tiles, corners = [Tile(i, 5) for i in range(12)], [Corner(i) for i in range(20)]
        for t in tiles:
            t.v = ITILES[t.id]
            t.tiles = [tiles[j] for j in ITILESP[t.id]]
        for i in range(5):
            add_corner(corners[i], [tiles[0], tiles[ITILESP[0][(i+4) % 5]], tiles[ITILESP[0][i]]])
        for i in range(5):
            add_corner(corners[i+5], [tiles[3], tiles[ITILESP[3][(i+4) % 5]], tiles[ITILESP[3][i]]])
        for n, t in enumerate([(10,1,8),(1,10,6),(6,10,7),(6,7,11),(11,7,2),(11,2,9),(9,2,5),(9,5,4),(4,5,8),(4,8,1)]):
            add_corner(corners[10+n], [tiles[j] for j in t])
        connect(corners)
        return tiles, corners
    pt, pc = grid(size - 1)
    n = len(pt)
    tiles = [Tile(i, 5 if i < 12 else 6) for i in range(10 * 3**size + 2)]
    corners = [Corner(i) for i in range(20 * 3**size)]
    for i, old in enumerate(pt):
        tiles[i].v = old.v
        tiles[i].tiles = [tiles[c.id + n] for c in old.corners]
    for i, c in enumerate(pc):
        t = tiles[i + n]
        t.v = c.v
        for k in range(3):
            t.tiles[2*k] = tiles[c.corners[k].id + n]
            t.tiles[2*k+1] = tiles[c.tiles[k].id]
    nc = 0
    for old in pt:
        t = tiles[old.id]
        for k in range(t.n):
            add_corner(corners[nc], [t, t.tiles[k-1], t.tiles[k]])
            nc += 1
    connect(corners)
    return tiles, corners

# ---- SerpuloPlanetGenerator
gen = (repo / 'core/src/mindustry/maps/planet/SerpuloPlanetGenerator.java').read_text()
table = gen[gen.index('Block[][] arr ='):gen.index('ObjectMap<Block, Block> dec')]
ARR = [re.findall(r'Blocks\.(\w+)', row) for row in re.findall(r'\{(Blocks[^{}]*)\}', table)]
assert len(ARR) == 13 and all(len(r) == 13 for r in ARR)

def raw_height(p):
    return (math.pow(noise3d(0, 7, 0.5, 1/3, p[0]*5, p[1]*5 + 42.7, p[2]*5) * 1.01, 2.3) + 0.04) / 1.04

def block(p):
    height = min(max(raw_height(p) * 1.2, 0), 1)
    px, py, pz = (c * 5 for c in p)
    temp = min(max(abs(py * 2) / 5, 0), 1)
    temp += (noise3d(0, 7, 0.56, 1/3, px, py + 999 - 0.1, pz) - temp) * 0.5
    tar = noise3d(0, 4, 0.55, 1/2, px, py + 999, pz) * 0.3 + math.dist(p, (0, 0, 1)) * 0.2
    res = ARR[min(max(int(temp * 13), 0), 12)][min(max(int(height * 13), 0), 12)]
    if tar > 0.5:
        res = {'sporeMoss': 'shale', 'moss': 'shale'}.get(res, res)
    return 'sand' if res == 'salt' else res

SPRITE = {'water': 'shallow-water', 'deepwater': 'deep-water', 'darksandWater': 'darksand-water', 'sandWater': 'sand-water',
          'darksand': 'darksand1', 'sand': 'sand-floor1', 'darksandTaintedWater': 'darksand-tainted-water', 'stone': 'stone1',
          'snow': 'snow1', 'iceSnow': 'ice-snow1', 'ice': 'ice1', 'basalt': 'basalt1', 'moss': 'moss1',
          'sporeMoss': 'spore-moss1', 'hotrock': 'hotrock1', 'shale': 'shale1', 'taintedWater': 'tainted-water',
          'deepTaintedWater': 'deep-tainted-water'}
colors = {}
def color(name):
    if name not in colors:
        base = SPRITE[name]
        found = next((p for n in (base, base.rstrip('1'), base + '1') for p in repo.glob(f'core/assets-raw/sprites/**/{n}.png')), None)
        assert found, 'no sprite for ' + name
        px = [c for c in Image.open(found).convert('RGBA').get_flattened_data() if c[3] > 127]
        colors[name] = tuple(sum(c[i] for c in px) // len(px) for i in range(3))
    return colors[name]

# ---- ErekirPlanetGenerator. Its ridged noise (from Arc) is redone here on the simplex one, so the patches differ a little.
def ridged(seed, x, y, z, octaves, freq):
    value, weight, amp = 0, 1, 1
    for octave in range(octaves):
        signal = (1 - abs(raw3d(seed + octave, x*freq, y*freq, z*freq))) ** 2 * weight
        weight = min(max(signal * 2, 0), 1)
        value += signal * amp
        amp *= 0.5; freq *= 2
    return value * 1.25 - 1

def erekir_height(p):
    return noise3d(0, 8, 0.7, 1/0.9, 10 + p[0], 10 + p[1], 10 + p[2])

TERRAIN = ['regolith'] * 4 + ['yellowStone', 'rhyolite', 'rhyolite', 'carbonStone']

def erekir_block(p):
    px, py, pz = p
    ice = math.dist(p, (0, 0, 1)) * 2.2 - noise3d(0, 8, 0.54, 1.4, 10 + px, 10 + py, 10 + pz) * 2.9
    res = TERRAIN[min(max(int(min(max(erekir_height(p) * 1.2, 0), 1) * 8), 0), 7)]
    if ice < 0.3 + abs(ridged(8, px + 4, py + 8, pz + 1, 2, 0.9)) * 0.3: return 'crystalFloor'
    if ice < 0.6 and res in ('rhyolite', 'yellowStone', 'regolith'): return 'carbonStone'
    if ice < 3.1 - 0.3 and ridged(7, px + 2, py + 8, pz + 1, 2, 0.83) > 0.28: res = 'beryllicStone'
    if ice > 3.1: return 'redStone'
    return 'regolith' if ice > 2.7 else res

SPRITE.update({'regolith': 'regolith1', 'yellowStone': 'yellow-stone1', 'rhyolite': 'rhyolite1', 'carbonStone': 'carbon-stone1',
               'crystalFloor': 'crystal-floor1', 'beryllicStone': 'beryllic-stone1', 'redStone': 'red-stone1'})

# ---- write the tables
def q(v, scale=1.0): return '{%d,%d,%d}' % tuple(round(c * scale * 16000) for c in v)
water = 2 / 13
tiles, corners = grid(5)
lift = lambda p: 1 + (max(raw_height(p), water) - water) * 0.12
sectors, _ = grid(3)
sectors_e, _ = grid(2)                       # Erekir has larger sectors
lift_e = lambda p: 1 + erekir_height(p) ** 3 * 0.06

presets = dict((n, int(i)) for n, i in re.findall(r'(\w+):(\d+)', re.search(r'presets:\{([^}]*)\}', (repo / 'core/assets/planets/serpulo.json').read_text()).group(1)))
names = (out / 'tools/sectors.txt').read_text().split()
for name in names:
    if name.startswith('sector-'): presets[name] = int(name[7:])
for x in json.load(zipfile.ZipFile(out / 'data/content-160.9.zip').open('sector.json')):    # Erekir: its own grid
    if x and x['name'] in ('onset', 'aegis', 'lake', 'intersect', 'atlas', 'basin', 'marsh', 'peaks', 'caldera-erekir', 'stronghold', 'siege', 'crossroads', 'ravine', 'crevice', 'karst', 'origin', 'split'): presets[x['name']] = x['sector']['id']
ref = next(x for x in json.load(zipfile.ZipFile(out / 'data/content-160.9.zip').open('sector.json')) if x and x['name'] == 'groundZero')
centre = ref['sector']['rect']['center']
assert math.dist(sectors[presets['groundZero']].v, norm((centre['x'], centre['y'], centre['z']))) < 1e-3, 'grid order differs from the game'

h = ['// Generated by tools/gen_planet.py from Mindustry (GPL-3.0). Vectors are in 1/16000 of the radius.',
     f'#define PLANET_TILES {len(tiles)}', f'#define PLANET_CORNERS {len(corners)}',
     'typedef struct { short v[3]; unsigned char rgb[3], n; unsigned short corner[6]; } PlanetTile;',
     'typedef struct { short v[3], corner[6][3]; unsigned char n; } PlanetSector;',
     'static const short PLANET_CORNER[PLANET_CORNERS][3] = {']
h.append(','.join(q(c.v, lift(c.v)) for c in corners) + '};')
h.append('static const PlanetTile PLANET_TILE[PLANET_TILES] = {')
for t in tiles:
    h.append('{%s,{%d,%d,%d},%d,{%s}},' % (q(t.v, lift(t.v)), *color(block(t.v)), t.n, ','.join(str(c.id) for c in t.corners)))
h.append('};')
h.append('static const short PLANET_CORNER_E[PLANET_CORNERS][3] = {')
h.append(','.join(q(c.v, lift_e(c.v)) for c in corners) + '};')
h.append('static const PlanetTile PLANET_TILE_E[PLANET_TILES] = {')
for t in tiles:
    h.append('{%s,{%d,%d,%d},%d,{%s}},' % (q(t.v, lift_e(t.v)), *color(erekir_block(t.v)), t.n, ','.join(str(c.id) for c in t.corners)))
h.append('};')
h.append('static const PlanetSector PLANET_SECTOR[%d] = {   // in the order of sectors.txt' % len(names))
for name in names:
    t = (sectors_e if name in ('onset', 'aegis', 'lake', 'intersect', 'atlas', 'basin', 'marsh', 'peaks', 'caldera-erekir', 'stronghold', 'siege', 'crossroads', 'ravine', 'crevice', 'karst', 'origin', 'split') else sectors)[presets[name]]
    ring = [q(c.v, 1.05) for c in t.corners] + ['{0,0,0}'] * (6 - t.n)
    h.append('{%s,{%s},%d},  // %s' % (q(t.v, 1.05), ','.join(ring), t.n, name))
h.append('};')
(out / 'source/planet_gen.h').write_text('\n'.join(h) + '\n')

# a preview of the globe, to check it without a console
if len(sys.argv) > 3:
    from PIL import ImageDraw
    size = 480
    img = Image.new('RGB', (size, size))
    draw = ImageDraw.Draw(img)
    ez = sectors[presets['groundZero']].v
    ex = norm((ez[2], 0, -ez[0]))
    ey = (ez[1]*ex[2] - ez[2]*ex[1], ez[2]*ex[0] - ez[0]*ex[2], ez[0]*ex[1] - ez[1]*ex[0])
    dot = lambda a, b: sum(i*j for i, j in zip(a, b))
    xy = lambda v, s=1.0: (size/2 + dot(v, ex)*s*220, size/2 - dot(v, ey)*s*220)
    for t in sorted(tiles, key=lambda t: dot(t.v, ez)):
        if dot(t.v, ez) > 0:
            draw.polygon([xy(c.v, lift(c.v)) for c in t.corners], fill=color(block(t.v)))
    for name in names:
        t = sectors[presets[name]]
        if dot(t.v, ez) > 0.1:
            draw.line([xy(c.v, 1.05) for c in t.corners + [t.corners[0]]], fill=(255, 211, 127), width=2)
            draw.text(xy(t.v, 1.05), name, fill=(255, 255, 255))
    img.save(sys.argv[3])

# ---- names and descriptions in English and French, from the game's own bundles
def bundle(file):
    found = {}
    for line in (repo / 'core/assets/bundles' / file).read_text().splitlines():
        if line.startswith('sector.') and '=' in line:
            key, value = line.split('=', 1)
            found[key.strip()] = value.strip()
    return found

def clean(s):
    s = s.replace('\\n', '\n').replace('’', "'").replace('…', '...').replace('œ', 'oe')
    s = re.sub(r'\[[^\]\n]*\]|:[a-z-]+:', '', s)
    return ''.join(c for c in s if c == '\n' or ' ' <= c <= 'ÿ')

def wrap(s, width=60, most=8):
    import textwrap
    lines = [l for part in s.split('\n') if part.strip() for l in textwrap.wrap(part, width)]
    if len(lines) > most:
        lines = lines[:most]
        lines[-1] = lines[-1][:width - 3].rstrip(' .') + '...'
    return '\n'.join(lines)

NUMBERED = ("Sector", "Secteur")
ABOUT = ("Uncharted ground, reached from a neighbouring sector.", "Terrain inexploré, atteint depuis un secteur voisin.")
lit = lambda s: json.dumps(s, ensure_ascii=False)
h = ['// Generated by tools/gen_planet.py from the bundles of Mindustry (GPL-3.0). [0] English, [1] French.',
     'static const struct { const char *name, *text; } PLANET_TEXT[2][%d] = {' % len(names)]
for french, file in enumerate(('bundle.properties', 'bundle_fr.properties')):
    words = bundle(file)
    h.append('{')
    for name in names:
        h.append('{%s,\n %s},' % (lit(clean(words.get(f'sector.{name}.name', name) if not name.startswith('sector-') else f'{NUMBERED[french]} {name[7:]}')),
                                  lit(wrap(clean(words.get(f'sector.{name}.description', '') if not name.startswith('sector-') else ABOUT[french])))))
    h.append('},')
h.append('};')
(out / 'source/sector_text.h').write_text('\n'.join(h) + '\n')
