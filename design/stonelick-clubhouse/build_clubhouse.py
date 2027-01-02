# The Golf Club at Stonelick Hills' clubhouse as a mod model:
#   blender --background --factory-startup --python build_clubhouse.py -- <mod folder> <work folder> [--export] [--shots a,b]
# Measured from the course's aerial photo and three photos (solve.py: their cameras and the heights; cams1.json).
# u: along the front to the right (east), v: away from the lake, h: up from the pond's surface, metres.
import bpy, math, os, random, sys, json
import numpy as np
from mathutils import Vector
A = sys.argv[sys.argv.index('--') + 1:]; MOD, WORK = A[:2]; HERE = os.path.dirname(os.path.abspath(__file__))
random.seed(5); rng = np.random.default_rng(5); os.makedirs(os.path.join(WORK, 'textures'), exist_ok=True)
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
bpy.context.scene.name = 'Stonelick clubhouse'
exec(open(os.path.join(HERE, 'kit.py'), encoding='utf8').read())

# ---------------------------------------------------------------- pictures
_pic = picture
# (the game's daylight draws colours lighter and yellower than they are: these bring them back)
SUNLIT = dict(st_shingle=(.43, .38, .37), st_metal=(.30, .62, .98), st_siding=(1.12, .93, .82), st_stone=(.92, .86, .84), st_timber=(.8, .75, .75))
def picture(name, rgb): return _pic(name, np.clip(rgb * np.array(SUNLIT.get(name, (1, 1, 1))), 0, 1) ** (1 / 2.2))     # (colours here are light, a picture keeps them brightened)
def ashlar(size=1024, rows=16):                   # pale limestone, coursed, blocks of mixed length
    base = np.zeros((size, size, 3)); n = fbm(size, size, 24, 24, 5); y = 0; rh = size // rows
    pal = np.array([(.50, .435, .335), (.56, .50, .40), (.44, .375, .28), (.52, .45, .34), (.40, .35, .28), (.55, .46, .33)])
    for r in range(rows):
        x0 = int(rng.integers(0, 60)); x = x0; cuts = []
        while x < size + x0: cuts.append(x); x += int(rng.integers(50, 170))
        if size + x0 - cuts[-1] < 45: cuts.pop()
        cuts.append(size + x0)
        for a, b in zip(cuts, cuts[1:]):
            c = pal[rng.integers(len(pal))] * (.88 + .24 * rng.random()); xs = np.arange(a, b) % size
            base[r * rh:(r + 1) * rh, xs] = c
            for e in (a, a + 1, a + 2): base[r * rh:(r + 1) * rh, e % size] = (.25, .22, .175)
        base[r * rh:r * rh + 3] = (.25, .22, .175)
    return base * (.72 + .5 * n)[..., None]
def lap(rows=16, size=1024):                      # lapped siding
    s = mix((.255, .180, .105), (.315, .228, .138), fbm(size, size, 60, 4, 4)); y = (np.arange(size) / size * rows) % 1
    return s * np.where(y > .9, .5, np.where(y < .06, 1.1, 1.0))[:, None, None]
def shingles(size=1024, rows=24):
    out = np.zeros((size, size, 3)); rh = size / rows; n = fbm(size, size, 90, 90, 3)
    for r in range(rows):
        a, b = int(r * rh), int((r + 1) * rh); x = 0; off = int(rng.integers(0, 40))
        while x < size:
            w = int(rng.integers(20, 48)); c = np.array((.125, .074, .046)) * (.72 + .62 * rng.random())
            out[a:b, (np.arange(x, min(x + w, size)) + off) % size] = c; x += w
        out[b - 3:b] *= .5
    return out * (.75 + .5 * n)[..., None]
def flags(size=1024, k=11):                       # broken flagstone
    g = (np.stack(np.meshgrid(np.arange(k), np.arange(k), indexing='ij'), -1) + .15 + .7 * rng.random((k, k, 2))) / k
    pts = np.concatenate([g.reshape(-1, 2) + (i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)]); tone = np.tile(.75 + .45 * rng.random(k * k), 9)
    yy, xx = np.meshgrid(np.arange(size) / size, np.arange(size) / size, indexing='ij'); d1 = np.full((size, size), 9.); d2 = d1.copy(); t = d1.copy()
    for p, q in zip(pts, tone):
        if not (-.2 < p[0] < 1.2 and -.2 < p[1] < 1.2): continue
        d = np.hypot(yy - p[0], xx - p[1]); m = d < d1; d2 = np.where(m, d1, np.minimum(d2, d)); t = np.where(m, q, t); d1 = np.where(m, d, d1)
    c = np.array((.36, .325, .265))[None, None] * t[..., None] * (.75 + .5 * fbm(size, size, 30, 30, 4))[..., None]
    return np.where((d2 - d1 < .006)[..., None], np.array((.17, .155, .13)), c)
P['stone'] = picture('st_stone', ashlar()); P['siding'] = picture('st_siding', lap()); P['shingle'] = picture('st_shingle', shingles()); P['flag'] = picture('st_flag', flags())
P['metal'] = picture('st_metal', mix((.060, .098, .125), (.082, .128, .158), fbm(512, 512, 3, 20, 4)))
P['timber'] = picture('st_timber', boards(wood((.10, .042, .022), (.17, .075, .040)), 8))
P['column'] = picture('st_column', mix((.47, .43, .36), (.60, .55, .47), fbm(512, 512, 20, 20, 4)))
for k, r in (('stone', .9), ('siding', .8), ('shingle', .95), ('flag', .9), ('metal', .85), ('timber', .7), ('column', .8)): M[k] = material(k, k, rough=r)
for n, c, r in (('white', (.62, .595, .54), .55), ('cap', (.52, .475, .39), .85), ('soffit', (.30, .27, .225), .8), ('glass', (.030, .042, .044), .10), ('dark', (.018, .018, .018), .6),
                ('floor', (.27, .25, .21), .85), ('steps', (.36, .34, .30), .85), ('steel', (.33, .33, .32), .5), ('umbrella', (.34, .085, .035), .9), ('teal', (.36, .41, .42), .5), ('cream', (.40, .32, .21), .85), ('gutter', (.075, .055, .045), .6), ('seam', (.008, .024, .048), .8)):
    M[n] = material(n, colour=c, rough=r)

C = Model('stonelick_clubhouse')
E, S, LOW, FL, PAT = 6.1, .5005, -1.0, 2.6, 1.10   # eaves, pitch, bottom of everything, floor, terrace
CU, CV = -11.2, 1.6                                 # the round roof's middle

# ---------------------------------------------------------------- helpers
def quad(mat, pts, out, tile=2., up=None):
    pts = [Vector(p) for p in pts]; pts = [p for i, p in enumerate(pts) if (p - pts[i - 1]).length > 1e-5]
    if len(pts) < 3: return
    i = max(range(len(pts)), key=lambda k: (pts[(k + 1) % len(pts)] - pts[k]).cross(pts[(k + 2) % len(pts)] - pts[k]).length); pts = pts[i:] + pts[:i]
    n = Vector()
    for i in range(1, len(pts) - 1): n += (pts[i] - pts[0]).cross(pts[i + 1] - pts[0])
    if n.dot(Vector(out)) < 0: pts.reverse()
    C.flat(mat, pts, tile, up)
def clip(poly, f):                                  # what's left of a flat outline where f(u, v) >= 0 (f linear)
    out = []
    for i, p in enumerate(poly):
        q = poly[(i + 1) % len(poly)]; a, b = f(*p), f(*q)
        if a >= 0: out.append(p)
        if (a >= 0) != (b >= 0): t = a / (a - b); out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out
def rect(a, b, c, d): return [(a, b), (c, b), (c, d), (a, d)]
def slopes(mat, foot, planes, tile=3.0, ups=None):
    """The lowest of some planes over an outline: a hipped roof"""
    for i, f in enumerate(planes):
        p = foot
        for j, g in enumerate(planes):
            if j != i: p = clip(p, lambda u, v: g(u, v) - f(u, v)) if len(p) > 2 else p
        if len(p) < 3: continue
        gu, gv = f(1, 0) - f(0, 0), f(0, 1) - f(0, 0)
        quad(mat, [(u, v, f(u, v)) for u, v in p], (0, 0, 1), tile, (gu, gv, gu * gu + gv * gv))
def fascia(path, h, th=.24):
    for (a, b), (c, d) in zip(path, path[1:]):
        t = Vector((c - a, d - b, 0)).normalized(); o = (t.y, -t.x, 0); quad('white', [(a, b, h - th), (c, d, h - th), (c, d, h - .08), (a, b, h - .08)], o); quad('gutter', [(a, b, h - .08), (c, d, h - .08), (c, d, h + .02), (a, b, h + .02)], o)
def under(r, h): quad('soffit', [(u, v, h) for u, v in r], (0, 0, -1))
def wall(p, q, lo, hi, base=3.75, out=None, sid='siding', cap=True):
    """Stone up to `base`, siding above; out: to the right of p to q"""
    t = (Vector((*q, 0)) - Vector((*p, 0))).normalized(); n = Vector((t.y, -t.x, 0))
    b = min(base, hi)
    if b > lo: quad('stone', [(*p, lo), (*q, lo), (*q, b), (*p, b)], n, 2.6)
    if hi > b: quad(sid, [(*p, max(b, lo)), (*q, max(b, lo)), (*q, hi), (*p, hi)], n, 2.4)
    if cap and hi > b > lo: bar('cap', p, q, b, .10, .07)
def bar(mat, p, q, z, h, d, skip_ends=False):
    """A board on a wall's face from p to q, h high at z, standing d out from it"""
    p, q = Vector((*p, 0)), Vector((*q, 0)); t = (q - p).normalized(); n = Vector((t.y, -t.x, 0)) * d; a, b = Vector((0, 0, z)), Vector((0, 0, z + h))
    quad(mat, [p + n + a, q + n + a, q + n + b, p + n + b], n); quad(mat, [p + b, q + b, q + n + b, p + n + b], (0, 0, 1)); quad(mat, [p + a, q + a, q + n + a, p + n + a], (0, 0, -1))
    if not skip_ends: quad(mat, [p + a, p + n + a, p + n + b, p + b], -t); quad(mat, [q + a, q + n + a, q + n + b, q + b], t)
def window(p, t, w, lo, hi, panes=2, transom=.64, cross=True, door=False, fr=.075, grid=True):
    """In a wall's face: p its left foot (as seen from outside), t the way right"""
    p = Vector((p[0], p[1], 0)); t = Vector((t[0], t[1], 0)).normalized(); n = Vector((t.y, -t.x, 0)); q = p + t * w
    at = lambda x, z, d: p + t * x + n * d + Vector((0, 0, z))
    quad('glass', [at(0, lo, .03), at(w, lo, .03), at(w, hi, .03), at(0, hi, .03)], n)
    def b(x0, z0, x1, z1, d=.075, m='white'):
        quad(m, [at(x0, z0, d), at(x1, z0, d), at(x1, z1, d), at(x0, z1, d)], n)
        for (xa, za, xb, zb), o in (((x0, z0, x1, z0), Vector((0, 0, -1))), ((x0, z1, x1, z1), Vector((0, 0, 1))), ((x0, z0, x0, z1), -t), ((x1, z0, x1, z1), t)):
            quad(m, [at(xa, za, 0), at(xb, zb, 0), at(xb, zb, d), at(xa, za, d)], o)
    for x in (0, w - fr): b(x, lo, x + fr, hi)
    b(-.03, hi - fr, w + .03, hi + .03, .09)
    b(-.05, lo - .05, w + .05, lo + (.05 if not door else .22), .11)
    mid = lo + (hi - lo) * transom
    if cross: b(fr, mid - .04, w - fr, mid + .04)
    for k in range(1, panes): x = w * k / panes; b(x - .045, lo, x + .045, hi)
    if grid and cross:                              # the small bars in the top lights
        for k in range(panes): x = w * (k + .5) / panes; b(x - .014, mid, x + .014, hi, .05)
        z = (mid + hi) / 2; b(fr, z - .014, w - fr, z + .014, .05)
def ring(R, a): a = math.radians(a); return (CU + R * math.cos(a), CV + R * math.sin(a))

# ---------------------------------------------------------------- the shingle roofs
W2 = lambda u, v: E + S * (u + 23.5); SO = lambda u, v: E + S * (v + 6.4); NO = lambda u, v: E + S * (14.7 - v); EA = lambda u, v: E + S * (21.5 - u)
for r in (rect(4.7, -6.4, 21.5, 14.7), rect(CU, -2.7, 4.7, 14.7), rect(-23.5, 1.9, CU, 14.7)): slopes('shingle', r, [W2, SO, NO, EA])
W1 = lambda u, v: E + S * (u + 25.2); SS = lambda u, v: E + S * (v - 1.4)
slopes('shingle', rect(-25.2, 1.4, -14, 14.7), [W1, SS, NO])
slopes('shingle', rect(6.6, 6, 18.2, 17.8), [lambda u, v: E + S * (u - 6.6), lambda u, v: E + S * (18.2 - u), lambda u, v: E + S * (17.8 - v)])
slopes('shingle', rect(14, .6, 22.9, 8.4), [lambda u, v: E + S * (v - .6), lambda u, v: E + S * (8.4 - v), lambda u, v: E + S * (22.9 - u)])
fascia([(4.7, -6.4), (21.5, -6.4), (21.5, .6), (22.9, .6), (22.9, 8.4), (21.5, 8.4), (21.5, 14.7), (18.2, 14.7), (18.2, 17.8), (6.6, 17.8), (6.6, 14.7), (-25.2, 14.7), (-25.2, 1.4), (-22.5, 1.4)], E)
UE = SO(0, -2.7); fascia([(-6, -2.7), (4.7, -2.7)], UE)
for r in (rect(4.7, -6.4, 21.5, 14.7), rect(21.5, .6, 22.9, 8.4), rect(6.6, 14.7, 18.2, 17.8), rect(-25.2, 1.4, 4.7, 14.7)): under(r, E - .22)
under(rect(-6, -2.7, 4.7, -1.9), UE - .22)
# the white board up the end of the lower slope, and the siding behind it
quad('white', [(4.68, -6.4, E - .24), (4.68, -2.7, UE - .26), (4.68, -2.7, UE + .03), (4.68, -6.4, E + .03)], (-1, 0, 0))
quad('soffit', [(4.7, -6.4, E - .24), (4.7, -2.7, UE - .26), (5.05, -2.7, UE - .26), (5.05, -6.4, E - .24)], (0, 0, -1))
quad('siding', [(5.05, -6.2, E - .24), (5.05, -1.9, E - .24), (5.05, -1.9, SO(0, -1.9)), (5.05, -6.2, SO(0, -6.2) - .02)], (-1, 0, 0), 2.4)

# ---------------------------------------------------------------- the round metal roof, its seams
RO, TOP, N = 12.55, 12.1, 108; ch = lambda r: TOP - (TOP - E - .05) * r / RO
def edge(a, r):                                     # its back is cut off upright at v 1.9
    y = r * math.sin(a); lim = 1.9 - CV
    if y > lim: r = lim / math.sin(a)
    return Vector((CU + r * math.cos(a), CV + r * math.sin(a), ch(r)))
A0, A1 = math.radians(-181.2), math.radians(1.2)
for k in range(N):
    a, b = A0 + (A1 - A0) * k / N, A0 + (A1 - A0) * (k + 1) / N
    rs = (.3, 4.5, 8.5, RO)
    for r0, r1 in zip(rs, rs[1:]):
        p = [edge(a, r0), edge(a, r1), edge(b, r1), edge(b, r0)]
        C.face('metal', p, [(0, r0 / 3), (0, r1 / 3), (.12, r1 / 3), (.12, r0 / 3)], True)
    p, q = edge(a, RO), edge(b, RO); d = Vector((0, 0, .26))
    o = Vector((math.cos(a), math.sin(a), 0)); m = Vector((0, 0, .08)); quad('white', [p - d, q - d, q - m, p - m], o); quad('gutter', [p - m, q - m, q, p], o)
    i0, i1 = ring(8.6, math.degrees(a)), ring(8.6, math.degrees(b)); z = E - .2
    quad('soffit', [(p.x, p.y, z), (q.x, q.y, z), (*i1, z), (*i0, z)], (0, 0, -1))
    start = 1.2 if k % 4 == 0 else 3.2 if k % 2 == 0 else 5.4
    p, q = edge(a, start), edge(a, RO); s = Vector((-math.sin(a), math.cos(a), 0)) * .018; h = Vector((0, 0, .055))
    if (q - p).length > 1:
        quad('seam', [p - s, q - s, q - s + h, p - s + h], -s); quad('seam', [p + s, q + s, q + s + h, p + s + h], s); quad('seam', [p - s + h, q - s + h, q + s + h, p + s + h], (0, 0, 1))
quad('siding', [(CU - 8, 1.9, ch(8)), (CU, 1.9, ch(.3)), (CU + 8, 1.9, ch(8))], (0, 1, 0), 2.4)
for o in (1, -1): quad('metal', [(-23.5, 1.9, E - .1), (CU, 1.9, E - .1), (CU, 1.9, SO(0, 1.9)), ((SO(0, 1.9) - E) / S - 23.5, 1.9, SO(0, 1.9)), (-23.5, 1.9, E)], (0, o, 0))
C.lathe('metal', (CU, CV, ch(.55)), [(.62, 0), (.58, .06), (.36, .12), (.34, .22), (.20, .27)], 14)

# chimney
C.box('stone', (-20.15, -1.3, 7.2), (-19.2, 1.1, 11.45), 2.6); C.box('cap', (-20.24, -1.39, 11.45), (-19.11, 1.19, 11.58))
for v in (-.65, .45): C.box('dark', (-19.9, v - .28, 11.58), (-19.45, v + .28, 11.74), skip='b')

# ---------------------------------------------------------------- the walls
G = LOW
wall((-24.4, 1.95), (-22.4, 1.95), G, E - .2); wall((-22.4, 1.95), (-19.6, 1.95), FL, E - .2, FL + .2); window((-21.7, 1.95), (1, 0), 1.3, 3.5, 5.3, 2); wall((-24.4, 13.8), (-24.4, 1.95), G, E - .2)                     # west end
for v in (11.85, 5.15): window((-24.4, v), (0, -1), 1.5, 5.02, 5.72, 2, .5, grid=False, fr=.06)
wall((7.5, 13.8), (-24.4, 13.8), G, E - .2, 3.2)                                                                  # north
wall((20.7, 13.8), (17.3, 13.8), G, E - .2, 3.2); wall((17.3, 13.8), (17.3, 16.9), G, E - .2, 3.2); wall((17.3, 16.9), (7.5, 16.9), G, E - .2, 3.2); wall((7.5, 16.9), (7.5, 13.8), G, E - .2, 3.2)
for a, b in (((20.7, -2.9), (20.7, 1.6)), ((20.7, 1.6), (22.1, 1.6)), ((22.1, 1.6), (22.1, 7.5)), ((22.1, 7.5), (20.7, 7.5)), ((20.7, 7.5), (20.7, 13.8))): wall(a, b, G, E - .2, 3.83)
GV = -2.0
wall((-4.2, GV), (5.05, GV), G, UE - .15, FL + .2); wall((5.05, GV), (5.05, -2.9), FL, E - .2, FL + .2)            # the tall wall with the great window
wall((5.05, -2.9), (20.7, -2.9), FL, E - .2, FL + .75)                                                            # behind the porch
for a in range(-181, -10, 6): wall(ring(8.6, a), ring(8.6, min(a + 6, -10)), FL, E - .2, FL + .35, cap=False)     # the round room
# corner boards
for u, v in ((-24.4, 1.95), (-24.4, 13.8), (20.7, 13.8), (22.1, 7.5), (22.1, 1.6), (7.5, 16.9), (17.3, 16.9)): C.box('white', (u - .07, v - .07, 3.86), (u + .07, v + .07, E - .2), skip='tb')

# ---------------------------------------------------------------- windows
def rwin(a, b, panes, lo=3.86, hi=5.78, door=False):
    p, q = Vector(ring(8.63, a)), Vector(ring(8.63, b)); s = .02 + 8.6 * (1 - math.cos(math.radians((b - a) / 2)))
    m = ((p + q) / 2 - Vector((CU, CV))).normalized() * s; window(p + m, q - p, (q - p).length, lo, hi, panes, door=door)
for a, b, n in ((-135.5, -121, 3), (-115, -100.5, 3), (-87.5, -79.5, 2), (-72.5, -57.5, 3), (-52, -37, 3)): rwin(a, b, n)
rwin(-155, -149.5, 1, FL + .05, 5.6, True); rwin(-95, -91.2, 1)
window((-3.05, GV), (1, 0), .95, FL + .05, 5.6, 1, door=True); window((-1.55, GV), (1, 0), 1.6, 3.8, 5.75, 2)
# the great window: two rows of three lights, slanting bars in its top corner
window((2.0, GV), (1, 0), 2.3, 3.72, 5.78, 3); window((2.0, GV), (1, 0), 2.3, 6.08, 7.72, 3, .56, grid=False)
for x, w, n, d in ((5.7, 1.25, 2, 0), (7.55, 1.45, 2, 0), (9.3, 1.0, 1, 1), (10.7, 1.5, 2, 0), (12.75, 1.3, 2, 0), (14.2, 1.5, 2, 0), (16.05, 1.0, 1, 1), (17.35, 1.45, 2, 0), (18.95, 1.45, 2, 0)):
    window((x, -2.9), (1, 0), w, FL + .05 if d else 3.75, 5.7, n, door=bool(d))
for v0, v1, n in ((-1.75, -.35, 2), (-.05, 1.3, 2)): window((20.7, v0), (0, 1), v1 - v0, 3.92, 5.76, n)
window((20.95, 1.6), (1, 0), .85, 3.92, 5.76, 1)
for v0 in (2.4, 4.05, 5.7): window((22.1, v0), (0, 1), 1.42, 3.92, 5.76, 2)
# (north: guessed)
for x, w, n in ((-9.0, 1.8, 2), (-11.6, 1.8, 2), (-14.4, 1.8, 2), (7.2, 1.2, 1)): window((x + w, 13.8), (-1, 0), w, 3.6, 5.55, n)
for x in (15.6, 12.4, 9.2 + .1): window((x + .9, 16.9), (-1, 0), 1.9, 3.5, 5.5, 2)
window((4.5, 13.8), (-1, 0), 4.6, FL + .02, 5.6, 4, .74, door=True, grid=False)

# ---------------------------------------------------------------- the round porch: podium, piers, columns
def arc(R, a0, a1, step=5): n = max(1, round((a1 - a0) / step)); return [ring(R, a0 + (a1 - a0) * k / n) for k in range(n + 1)]
def curved(mat, R, a0, a1, lo, hi, out=1, tile=2.6, step=5):
    pts = arc(R, a0, a1, step); s = 0
    for p, q in zip(pts, pts[1:]):
        L = math.dist(p, q); f = [(*p, lo), (*q, lo), (*q, hi), (*p, hi)]; uv = [(s, lo / tile), (s + L / tile, lo / tile), (s + L / tile, hi / tile), (s, hi / tile)]
        if out < 0: f, uv = f[::-1], uv[::-1]
        C.face(mat, f, uv, True); s += L / tile
def flat_ring(mat, R0, R1, a0, a1, h, tile=2.6, step=5):
    for (p, q), (r, s) in zip(zip(arc(R0, a0, a1, step), arc(R0, a0, a1, step)[1:]), zip(arc(R1, a0, a1, step), arc(R1, a0, a1, step)[1:])): quad(mat, [(*p, h), (*q, h), (*s, h), (*r, h)], (0, 0, 1), tile)
PA, PB = -158, -30
curved('stone', 11.75, PA, PB, G, 3.50); curved('stone', 11.35, PA, PB, FL, 3.50, -1); curved('cap', 11.82, PA, PB, 3.50, 3.60); curved('cap', 11.28, PA, PB, 3.50, 3.60, -1); flat_ring('cap', 11.28, 11.82, PA, PB, 3.60)
curved('stone', 11.75, -182, PA, G, FL)                                                                           # (where the west steps come up)
flat_ring('floor', 8.4, 11.75, -182, -10, FL)
for a in (PA, PB): p, q = ring(11.28, a), ring(11.82, a); t = Vector((math.sin(math.radians(a)), -math.cos(math.radians(a)), 0)) * (1 if a == PA else -1); quad('stone', [(*p, FL), (*q, FL), (*q, 3.6), (*p, 3.6)], t, 2.6)
def column(u, v, lo, turn=0, hi=E - .2, pier=.45, foot=None):
    foot = FL if foot is None else foot
    m = Model('x'); m.box('stone', (-pier, -pier, foot), (pier, pier, lo - .1), 2.6, skip='tb'); m.box('cap', (-pier - .05, -pier - .05, lo - .1), (pier + .05, pier + .05, lo))
    m.lathe('column', (0, 0, lo), [(.37, 0), (.37, .10), (.31, .14), (.27, hi - lo - .22), (.35, hi - lo - .16), (.35, hi - lo)], 14); C.add(m, (u, v, 0), turn)
for a in (-178, -158, -138, -117.5, -97, -76.5, -56, -35.5): column(*ring(11.45, a), 3.78, math.radians(a), foot=G if a > -170 else FL)

# the west steps, going up beside the podium under a sloping wall
def steps(n, z0, z1, lohi, mat='steps', bottom=G):
    """lohi(k): the outline of the k-th step's top, front edge first"""
    for k in range(n):
        z = z0 + (z1 - z0) * (k + 1) / n; p = lohi(k); quad(mat, [(*q, z) for q in p], (0, 0, 1)); a, b = p[0], p[1]
        o = Vector((b[1] - a[1], a[0] - b[0], 0)); quad(mat, [(*a, z0 if k == 0 else z - (z1 - z0) / n), (*b, z0 if k == 0 else z - (z1 - z0) / n), (*b, z), (*a, z)], o)
steps(9, PAT, FL, lambda k: [(-23.75, -4.3 + .36 * k), (-21.8, -4.3 + .36 * k), (-21.8, -4.3 + .36 * (k + 1)), (-23.75, -4.3 + .36 * (k + 1))])
quad('floor', [(-23.75, -1.06, FL), (-22, -1.06, FL), (-22, 1.95, FL), (-23.75, 1.95, FL)], (0, 0, 1))
def cheek(p, q, z0, z1, th=.36, lo=G, cap='cap'):
    """A wall from p to q with its top sloping from z0 to z1"""
    p, q = Vector((*p, 0)), Vector((*q, 0)); t = (q - p).normalized(); n = Vector((t.y, -t.x, 0)) * th / 2; z = lambda c, h: c + Vector((0, 0, h))
    for s in (1, -1): quad('stone', [z(p + n * s, lo), z(q + n * s, lo), z(q + n * s, z1), z(p + n * s, z0)], n * s, 2.6)
    for c, h, o in ((p, z0, -t), (q, z1, t)): quad('stone', [z(c - n, lo), z(c + n, lo), z(c + n, h), z(c - n, h)], o, 2.6)
    m = n * 1.18
    quad(cap, [z(p - m, z0 + .1), z(p + m, z0 + .1), z(q + m, z1 + .1), z(q - m, z1 + .1)], (0, 0, 1))
    for s in (1, -1): quad(cap, [z(p + m * s, z0), z(q + m * s, z1), z(q + m * s, z1 + .1), z(p + m * s, z0 + .1)], n * s)
    for c, h, o in ((p, z0, -t), (q, z1, t)): quad(cap, [z(c - m, h), z(c + m, h), z(c + m, h + .1), z(c - m, h + .1)], o)
cheek((-23.95, 1.9), (-23.95, -.9), 3.5, 3.5); cheek((-23.95, -.9), (-23.95, -4.5), 3.5, 2.15)

# the broad steps up from the terrace, between the podium and a sloping wall
def broad(k):
    v0 = -7.6 + .4 * k; v1 = v0 + .4
    e = lambda v: CU + math.sqrt(max(0, 11.7 ** 2 - (v - CV) ** 2))
    return [(e(v0), v0), (1.75, v0), (1.75, v1), (e(v1), v1)]
steps(10, PAT, FL, broad)
quad('floor', [(CU + 8, -3.6, FL), (4.9, -3.6, FL), (4.9, GV, FL), (CU + 8, GV, FL)], (0, 0, 1)); quad('floor', [(4.6, -5.6, FL), (20.7, -5.6, FL), (20.7, -2.9, FL), (4.6, -2.9, FL)], (0, 0, 1))
cheek((1.95, -3.7), (1.95, -7.9), 3.45, 1.95)
cheek((1.95, -3.7), (4.9, -3.7), 3.45, 3.45, .3)
cheek((1.95, -8.6), (4.7, -8.6), 1.75, 1.75, .3); cheek((1.95, -7.9), (1.95, -8.75), 1.75, 1.75, .36)
for v in (-5.0, -6.5): C.box('dark', (2.7, v - .5, G), (3.9, v + .5, 2.05), skip='b'); C.lathe('steel', (3.3, v, 2.05), [(.42, 0), (.42, .05), (.1, .08)], 12)

# ---------------------------------------------------------------- the long porch on the right
SV = -5.6
def parapet(p, q):
    """Stone, small square gaps, and a rail on top"""
    a, b = Vector((*p, 0)), Vector((*q, 0)); L = (b - a).length; t = (b - a) / L; n = Vector((t.y, -t.x, 0)) * .18
    quad('stone', [a + n + Vector((0, 0, G)), b + n + Vector((0, 0, G)), b + n + Vector((0, 0, 3.5)), a + n + Vector((0, 0, 3.5))], n, 2.6)
    quad('stone', [a - n + Vector((0, 0, FL)), b - n + Vector((0, 0, FL)), b - n + Vector((0, 0, 3.5)), a - n + Vector((0, 0, 3.5))], -n, 2.6)
    quad('cap', [a + n + Vector((0, 0, 3.5)), b + n + Vector((0, 0, 3.5)), b - n + Vector((0, 0, 3.5)), a - n + Vector((0, 0, 3.5))], (0, 0, 1))
    k = max(2, round(L / .62)); ang = math.atan2(t.y, t.x)
    for i in range(k + 1):
        m = Model('x'); m.box('stone', (-.2, -.17, 3.5), (.2, .17, 3.80), 2.6, skip='tb'); c = a + t * (.2 + (L - .4) * i / k); C.add(m, (c.x, c.y, 0), ang)
    m = Model('x'); m.box('cap', (0, -.2, 3.80), (L, .2, 3.92)); C.add(m, (a.x, a.y, 0), ang)
parapet((4.7, SV), (20.7, SV)); parapet((20.7, SV), (20.7, -2.9)); parapet((4.75, -3.7), (4.75, SV))
for u in (5.2, 10.4, 15.5, 20.6): column(u, SV + .05, 3.95, pier=.33, foot=G)
DU = json.loads(os.environ.get('GATE', '[11.2, 15.0]'))                                                          # the wooden doors under the porch
C.box('timber', (DU[0], SV - .24, G), (DU[1], SV - .1, 3.25), 1.6, skip='b')
for x in (DU[0] - .12, DU[1]): C.box('cap', (x, SV - .28, G), (x + .12, SV - .1, 3.3), skip='b')
C.box('cap', (DU[0] - .12, SV - .3, 3.25), (DU[1] + .12, SV - .1, 3.42))

# ---------------------------------------------------------------- the lookout tower
TU0, TU1, TV0, TV1, TE = -.25, 4.85, 1.55, 6.45, 13.06
R4 = (TU0 - .65, TV0 - .65, TU1 + .65, TV1 + .65); tm = ((R4[0] + R4[2]) / 2, (R4[1] + R4[3]) / 2)
slopes('shingle', rect(*R4), [lambda u, v: TE + .515 * (u - R4[0]), lambda u, v: TE + .515 * (R4[2] - u), lambda u, v: TE + .515 * (v - R4[1]), lambda u, v: TE + .515 * (R4[3] - v)])
fascia([(R4[0], R4[1]), (R4[2], R4[1]), (R4[2], R4[3]), (R4[0], R4[3]), (R4[0], R4[1])], TE, .22); under(rect(*R4), TE - .2)
c4 = [(TU0, TV0), (TU1, TV0), (TU1, TV1), (TU0, TV1)]
for a, b in zip(c4, c4[1:] + c4[:1]): wall(a, b, 8.6, TE - .18, 8.6, cap=False)
for u, v in c4: C.box('stone', (u - .3, v - .3, 8.6), (u + .3, v + .3, 11.5), 2.6, skip='b'); C.box('column', (u - .22, v - .22, 11.5), (u + .22, v + .22, TE - .2), skip='tb')
window((.6, TV0), (1, 0), .85, 10.45, 12.72, 1, .72, door=True, grid=False); window((1.75, TV0), (1, 0), 2.35, 11.68, 12.68, 3, cross=False)
for a, t in (((TU0, 4.95), (0, -1)), ((TU1, 3.05), (0, 1)), ((3.3, TV1), (-1, 0))):
    t = Vector((*t, 0)); a = Vector((*a, 0))
    for x, w, n in ((-.35, .55, 1), (.35, 1.2, 2), (1.7, .55, 1)): window(a + t * x, t, w, 12.12, 12.70, n, .5, grid=False, fr=.055)
BL = [(.35, TV0), (.35, .95)] + [(.35 + 4.5 * k / 8, .95 - .5 * math.sin(math.pi * k / 8)) for k in range(1, 8)] + [(4.85, .95), (4.85, TV0)]
quad('floor', [(*p, 10.40) for p in BL], (0, 0, 1)); quad('soffit', [(*p, 10.12) for p in BL], (0, 0, -1))
for a, b in zip(BL, BL[1:]):
    bar('white', a, b, 10.12, .28, .05, True); t = Vector((b[0] - a[0], b[1] - a[1], 0)).normalized(); n = Vector((t.y, -t.x, 0))
    for s in (1, -1): quad('dark', [(*a, 10.5), (*b, 10.5), (*b, 11.36), (*a, 11.36)], n * s)
    C.rod('white', [(*a, 11.42), (*b, 11.42)], .045, 6); C.rod('steel', [(*a, 10.4), (*a, 11.42)], .03, 5)

# ---------------------------------------------------------------- north: round bays, small arched dormers, the covered drop-off (their walls guessed)
def fan(cu, cv=13.0, R=3.5):
    z = NO(0, 10.6); s = lambda r: z - (z - E) * r / R; pts = [(cu + R * math.cos(math.radians(a)), cv + R * math.sin(math.radians(a))) for a in np.linspace(34, 146, 17)]
    for p, q in zip(pts, pts[1:]):
        C.face('metal', [(cu, cv, z), (*p, E), (*q, E)], [(0, 1), (0, 0), (.2, 0)]); quad('white', [(*p, E - .24), (*q, E - .24), (*q, E), (*p, E)], (p[0] - cu, p[1] - cv, 0))
        quad('soffit', [(*p, E - .22), (*q, E - .22), (cu, cv, E - .22)], (0, 0, -1))
    for p in (pts[0], pts[-1]): quad('metal', [(cu, cv, z), (*p, E), (cu, 10.6, z)], (0, 0, 1))
    w = [(cu + 2.75 * math.cos(math.radians(a)), cv + 2.75 * math.sin(math.radians(a))) for a in np.linspace(17, 163, 8)]
    for p, q in zip(w, w[1:]):
        wall(p, q, G, E - .2, 3.2)                                                    # (right of p to q is outwards)
        d = Vector(q) - Vector(p); window(Vector(p) + d * .12, d, d.length * .76, 3.5, 5.6, 1)
fan(-19.7); fan(-4.65)
def vault(u0, u1, v0, vside, vtop, hs, rise, front='glass', legs=()):
    """A shallow arched metal roof running out from the north slope"""
    m, w, n = (u0 + u1) / 2, (u1 - u0) / 2, 12
    f = lambda t: (m + w * t, hs + rise * (1 - t * t))
    for k in range(n):
        a, b = -1 + 2 * k / n, -1 + 2 * (k + 1) / n; (ua, ha), (ub, hb) = f(a), f(b); va, vb = [vside + (vtop - vside) * (1 - t * t) for t in (a, b)]
        C.face('metal', [(ua, va, ha), (ub, vb, hb), (ub, v0, hb), (ua, v0, ha)], [(0, 0), (.3, 0), (.3, 3), (0, 3)], True)
        quad('soffit', [(ua, va, ha - .16), (ub, vb, hb - .16), (ub, v0, hb - .16), (ua, v0, ha - .16)], (0, 0, -1))
        quad('white', [(ua, v0, ha - .2), (ub, v0, hb - .2), (ub, v0, hb + .02), (ua, v0, ha + .02)], (0, 1, 0))
        if k: C.box('metal', (ua - .018, max(va, vtop), ha - .02), (ua + .018, v0, ha + .045), skip='b')
    for u, o in ((u0, -1), (u1, 1)): quad('white', [(u, vside, hs - .2), (u, v0, hs - .2), (u, v0, hs + .02), (u, vside, hs + .02)], (o, 0, 0))
    return f
vault(-1.1, 5.6, 26.3, 15.0, 12.6, E, 1.08)
for u in (-.55, 5.05):
    for v in (25.5, 21.4, 17.3): column(u, v, 3.4, pier=.42, foot=G, hi=E - .2)
    C.box('white', (u - .16, 15, E - .42), (u + .16, 26.1, E - .02))
for u0, u1, v0, vs, vt in ((-16.3, -13.5, 11.9, 8.6, 7.9), (-11.2, -8.3, 11.9, 8.6, 7.9), (4.5, 7.4, 12.2, 8.9, 8.2)):
    h = NO(0, vs); vault(u0, u1, v0, vs, vt, h, .36); v = v0 - .25; a, b = u0 + .15, u1 - .15
    quad('siding', [(a, v, NO(0, v) - .1), (b, v, NO(0, v) - .1), (b, v, h + .1), ((a + b) / 2, v, h + .3), (a, v, h + .1)], (0, 1, 0), 2.4)
    for u, o in ((a, -1), (b, 1)): quad('siding', [(u, v, NO(0, v) - .1), (u, vs, h), (u, v, h)], (o, 0, 0), 2.4)
    window((b - .2, v), (-1, 0), b - a - .4, NO(0, v) + .3, h - .12, 3, cross=False)

# the box round the machines on the west slope
for a, b in (((-24.1, 6.2), (-22.2, 6.2)), ((-22.2, 6.2), (-22.2, 9.6)), ((-22.2, 9.6), (-24.1, 9.6)), ((-24.1, 9.6), (-24.1, 6.2))): wall(a, b, 6.4, 7.95, 6.4, cap=False, sid='cream'); wall(b, a, 6.4, 7.95, 6.4, cap=False, sid='cream')
for v in (7.1, 8.7): C.box('steel', (-23.8, v - .65, 6.5), (-22.5, v + .65, 7.7), skip='b'); C.lathe('dark', (-23.15, v, 7.7), [(.5, 0), (.5, .04)], 14)

# ---------------------------------------------------------------- the terrace and its wall in the pond
def about(c, R, a0, a1, n): return [(c[0] + R * math.cos(math.radians(a0 + (a1 - a0) * k / n)), c[1] + R * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(n + 1)]
rim = [(-24.9, -6.4)] + about((CU, CV), 15.9, -149, -71.5, 20) + about((-1.5, -5.5), 12.9, -104.7, -35.5, 18) + [(21.2, -13.0), (21.2, -9.0)]
s = 0
inner = []
for i, p in enumerate(rim):                         # the coping's inner edge
    a, b = Vector(rim[max(i - 1, 0)]), Vector(rim[min(i + 1, len(rim) - 1)]); d1 = (Vector(p) - a).normalized() if i else (b - Vector(p)).normalized(); d2 = (b - Vector(p)).normalized() if i < len(rim) - 1 else d1
    n1, n2 = Vector((-d1.y, d1.x)), Vector((-d2.y, d2.x)); m = (n1 + n2).normalized(); inner.append(tuple(Vector(p) + m * (.42 / max(.5, m.dot(n1)))))
for (p, q), (pi, qi) in zip(zip(rim, rim[1:]), zip(inner, inner[1:])):
    L = math.dist(p, q); C.face('stone', [(*p, G), (*q, G), (*q, 1.16), (*p, 1.16)], [(s, G / 2.6), (s + L / 2.6, G / 2.6), (s + L / 2.6, 1.16 / 2.6), (s, 1.16 / 2.6)]); s += L / 2.6
    o = Vector((q[1] - p[1], p[0] - q[0], 0)); quad('cap', [(*p, 1.16), (*q, 1.16), (*q, 1.28), (*p, 1.28)], o); quad('cap', [(*p, 1.28), (*q, 1.28), (*qi, 1.28), (*pi, 1.28)], (0, 0, 1)); quad('cap', [(*pi, PAT), (*qi, PAT), (*qi, 1.28), (*pi, 1.28)], -o)
from mathutils.geometry import tessellate_polygon
back = [(21.2, -7.0), (4.7, -7.0), (4.7, -5.5), (1.0, -5.5), (-4, -4), (-11, -4), (-20, -3), (-24.9, -2.6)]     # (its inner side is under the building)
top = inner + back
for t in tessellate_polygon([[Vector((*p, 0)) for p in top]]): quad('flag', [(*top[i], PAT) for i in t], (0, 0, 1), 5.2, (0, 1, 0))
# the long trough by the water on the right, and the umbrellas
C.box('cap', (8.9, -12.35, PAT), (20.2, -11.1, 1.52), skip='b'); C.box('teal', (9.05, -12.2, 1.52), (20.05, -11.25, 1.60), skip='b')
def table(u, v, turn):
    m = Model('x'); m.lathe('steel', (0, 0, PAT), [(.04, 0), (.035, 2.3)], 6); m.lathe('dark', (0, 0, PAT + .68), [(.55, 0), (.55, .04)], 14, bottom=True)
    r = [(1.45 * math.cos(math.tau * k / 8), 1.45 * math.sin(math.tau * k / 8)) for k in range(8)]
    for p, q in zip(r, r[1:] + r[:1]):
        m.face('umbrella', [(*p, PAT + 2.05), (*q, PAT + 2.05), (0, 0, PAT + 2.6)]); m.face('umbrella', [(*q, PAT + 2.04), (*p, PAT + 2.04), (0, 0, PAT + 2.58)]); m.face('umbrella', [(*p, PAT + 1.9), (*q, PAT + 1.9), (*q, PAT + 2.05), (*p, PAT + 2.05)])
    for k in range(4):
        c = Model('y'); c.box('dark', (-.21, -.21, PAT + .42), (.21, .21, PAT + .46)); c.box('dark', (-.21, .17, PAT + .46), (.21, .21, PAT + .88), skip='b')
        for x in (-.19, .19):
            for y in (-.19, .19): c.box('dark', (x - .015, y - .015, PAT), (x + .015, y + .015, PAT + .42), skip='tb')
        a = math.tau * k / 4 + .4; m.add(c, (.95 * math.cos(a), .95 * math.sin(a), 0), a - math.pi / 2)
    C.add(m, (u, v, 0), turn)
for i, (u, v) in enumerate(((-3.4, -14.7), (-.45, -16.0), (-3.9, -11.4), (2.65, -15.2), (.3, -11.9), (5.3, -13.0))): table(u, v, i * .7)

# ---------------------------------------------------------------- put in the middle, at height 0
OFF = (1.15, -3.95, -LOW); F = Model('clubhouse'); F.add(C, OFF); F.make()
xs = [v.co for o in F.obs if o.type == 'MESH' for v in o.data.vertices]; print('BOX', [(round(min(v[i] for v in xs), 2), round(max(v[i] for v in xs), 2)) for i in range(3)], 'TRIS', sum(len(p.vertices) - 2 for o in F.obs if o.type == 'MESH' for p in o.data.polygons))
if '--export' in A or '--save' in A: bpy.ops.wm.save_as_mainfile(filepath=os.path.join(WORK, 'stonelick_clubhouse.blend'), check_existing=False)
if '--export' in A: F.export('buildings'); sys.exit(0)

# ---------------------------------------------------------------- pictures of it, from where the photos were taken
sc = bpy.context.scene; J = json.load(open(os.path.join(HERE, 'cams1.json')))
w = bpy.data.worlds.new('sky'); sc.world = w; w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.55, .68, .85, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .75
sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 3.2; sun.data.color = (1, .9, .76); sun.data.angle = .02; sc.collection.objects.link(sun)
def patch(name, pts, h, c):
    me = bpy.data.meshes.new(name); me.from_pydata([(p[0] + OFF[0], p[1] + OFF[1], h + OFF[2]) for p in pts], [], [list(range(len(pts)))]); m = bpy.data.materials.new(name); m.use_nodes = True
    m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (*c, 1); m.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = .15 if name == 'pond' else 1; me.materials.append(m); sc.collection.objects.link(bpy.data.objects.new(name, me))
patch('pond', rect(-200, -300, 60, -8), 0, (.02, .03, .03)); patch('lawn', rect(-80, -6, 21, 80), .9, (.05, .11, .02)); patch('lawn2', rect(21, -11, 90, 80), .9, (.05, .11, .02))
cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera')); sc.collection.objects.link(cam); sc.camera = cam; cam.data.clip_end = 2000
sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'
from mathutils import Matrix
def shot(name, size, az, el, pos=None, look=None, lens=35, k=None):
    """az: where the sun stands, degrees from the way away from the lake, clockwise"""
    a, e = math.radians(az), math.radians(el); d = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))); sun.rotation_euler = d.to_track_quat('Z', 'Y').to_euler()
    sc.render.resolution_x, sc.render.resolution_y = size
    if k:
        p = J['cams'][k]; y, t, r = p[3:6]; Fw = Vector((math.sin(y) * math.cos(t), math.cos(y) * math.cos(t), math.sin(t))); R = Vector((math.cos(y), -math.sin(y), 0)); U = R.cross(Fw)
        R2 = R * math.cos(r) + U * math.sin(r); U2 = U * math.cos(r) - R * math.sin(r)
        cam.matrix_world = Matrix.Translation(Vector(p[:3]) + Vector(OFF)) @ Matrix((R2, U2, -Fw)).transposed().to_4x4(); cam.data.lens = math.exp(p[6]) / (size[0] / 2) * 36
    else:
        P0, L0 = Vector(pos) + Vector(OFF), Vector(look) + Vector(OFF); cam.matrix_world = Matrix.Translation(P0) @ (L0 - P0).to_track_quat('-Z', 'Y').to_matrix().to_4x4(); cam.data.lens = lens
    sc.render.filepath = os.path.join(WORK, name + '.png'); bpy.ops.render.render(write_still=True)
want = A[A.index('--shots') + 1].split(',') if '--shots' in A else []
if 'p1' in want: shot('p1r', (1500, 1000), 250, 25, k='1')
if 'p2' in want: shot('p2r', (1350, 702), 100, 25, k='2')
if 'p3' in want: shot('p3r', (1092, 732), 285, 20, k='3')
if 'north' in want: shot('northr', (1200, 700), 60, 35, (-22, 48, 16), (0, 8, 4), 35)
if 'top' in want: shot('topr', (1200, 1120), 150, 40, (0, -40, 60), (0, 3, 3), 45)
if 'near' in want: shot('nearr', (1200, 700), 230, 35, (-6, -34, 5), (-1, 0, 5), 28)
