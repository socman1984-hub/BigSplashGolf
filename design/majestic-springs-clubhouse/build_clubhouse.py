# Majestic Springs' clubhouse, the garden along its south side, and the bed of banana plants and lilies
# where the drive meets the parking lot, as mod models:
#   blender --background --factory-startup --python build_clubhouse.py -- <mod folder> <work folder> [--no-pictures]
#
# Measured from the course's aerial photo and one photo taken beside the banana plants (28 Dec 2026).
# Clubhouse: X north along the gable end with the sign (its front, -Y, looks east-south-east) from the
# roof's south corner, Y back along the ridge, Z up from the floor, metres.

import bpy, math, os, random, sys
import numpy as np
from mathutils import Vector, noise

MOD, WORK = sys.argv[sys.argv.index('--') + 1:][:2]
random.seed(11); rng = np.random.default_rng(11)
os.makedirs(os.path.join(WORK, 'textures'), exist_ok=True)
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'majestic-springs-barn', 'kit.py'), encoding='utf8').read())

W, L, EAVE, RIDGE, DOWN, IN = 20.2, 17.9, 2.70, 7.0, -.8, 1.7
s = mix((.17, .075, .040), (.33, .155, .085), np.clip(fbm(1024, 1024, 5, 6, 6) * .5 + fbm(1024, 1024, 2, 80, 4) * .5, 0, 1))
P['siding'] = picture('club_siding', boards(s, 12, .72))
P['roof'] = picture('club_roof', boards(mix((.040, .105, .090), (.070, .155, .132), fbm(1024, 1024, 4, 30, 5)), 8, .72))
P['mulch'] = picture('mulch', mix((.012, .009, .007), (.075, .055, .042), fbm(512, 512, 40, 60, 3)))
P['rock'] = picture('rock', mix((.17, .15, .13), (.40, .36, .31), fbm(512, 512, 8, 8, 6)))
def leaf_picture(name, a, b, rib):               # across the blade u, its midrib in the middle; fine veins out from it
    h = 512; u = np.abs(np.linspace(-1, 1, h))[None, :].repeat(h, 0); v = np.linspace(0, 1, h)[:, None].repeat(h, 1)
    c = mix(a, b, np.clip(.5 + .28 * np.sin((v * 46 + u * 5) * math.tau) + .5 * (fbm(h, h, 3, 9, 5) - .5), 0, 1))
    k = np.clip(1 - u / .045, 0, 1)[..., None]
    return picture(name, c * (1 - k) + np.array(rib) * k)
P['leaf'] = leaf_picture('banana_leaf', (.19, .37, .045), (.34, .55, .095), (.45, .48, .18))
P['stem'] = picture('banana_stem', mix((.17, .22, .06), (.40, .42, .15), fbm(512, 512, 2, 24, 4)))
for k, r in (('siding', .85), ('roof', .75), ('mulch', 1), ('rock', .95), ('leaf', .6), ('stem', .7)): M[k] = material(k, k, rough=r)
for n, c, r in (('white', (.66, .64, .60), .6), ('trim', (.42, .40, .36), .7), ('brown', (.10, .045, .025), .85), ('dark', (.012, .012, .012), .7),
                ('glass', (.05, .065, .075), .12), ('grey', (.36, .35, .33), .6), ('logo', (.07, .055, .04), .8), ('ball', (.80, .79, .76), .5),
                ('green', (.09, .20, .035), .85), ('lime', (.22, .36, .07), .85), ('grassy', (.17, .29, .05), .9), ('wine', (.10, .022, .028), .85),
                ('yellow', (.80, .52, .03), .7), ('pink', (.72, .06, .17), .6), ('pale', (.85, .42, .46), .6), ('wire', (.33, .33, .32), .5), ('dry', (.26, .17, .07), .95)):
    M[n] = material(n, colour=c, rough=r)

# ---------------------------------------------------------------- the clubhouse

C = Model('clubhouse')
def wall(mat, pts, out, tile=2.6):
    pts = [Vector(p) for p in pts]
    if (pts[1] - pts[0]).cross(pts[2] - pts[0]).dot(Vector(out)) < 0: pts.reverse()
    C.flat(mat, pts, tile)
mid, a, b, y0, y1 = W / 2, IN, W - IN, .5, L - .5
sl = (RIDGE - EAVE) / mid; under = lambda x: EAVE + sl * min(x, W - x) - .05
for y, o in ((y0, -1), (y1, 1)): wall('siding', [(a, y, DOWN), (b, y, DOWN), (b, y, under(b)), (mid, y, under(mid)), (a, y, under(a))], (0, o, 0))
for x, o in ((a, -1), (b, 1)): wall('siding', [(x, y0, DOWN), (x, y1, DOWN), (x, y1, under(x)), (x, y0, under(x))], (o, 0, 0))
def roof(at, quad, th=.09, seam=.45):
    """A slope from its low edge (0, 1) to its high one (2, 3), with standing seams up it"""
    q = [Vector(p) for p in quad]
    if (q[1] - q[0]).cross(q[2] - q[0]).z < 0: q = [q[1], q[0], q[3], q[2]]
    up, t = q[3] - q[0], Vector((0, 0, th)); at.flat('roof', [p + t for p in q], 3.6, up); at.flat('brown', q[::-1], 2, up)
    for i in range(4):
        e = [q[i], q[(i + 1) % 4], q[(i + 1) % 4] + t, q[i] + t]
        at.face('trim' if i % 2 else 'roof', e)
    n = int((q[1] - q[0]).length / seam); w = (q[1] - q[0]).normalized() * .018; h = Vector((0, 0, th + .035))
    for k in range(1, n):
        lo, hi = q[0].lerp(q[1], k / n), q[3].lerp(q[2], k / n)
        at.flat('roof', [lo - w + t, lo + h, hi + h, hi - w + t][::-1] if ((lo + h) - (lo - w + t)).cross(hi - lo).z < 0 else [lo - w + t, lo + h, hi + h, hi - w + t], 3.6, up)
        at.flat('roof', [lo + h, lo + w + t, hi + w + t, hi + h][::-1] if ((lo + w + t) - (lo + h)).cross(hi - lo).z < 0 else [lo + h, lo + w + t, hi + w + t, hi + h], 3.6, up)
roof(C, [(0, 0, EAVE), (0, L, EAVE), (mid, L, RIDGE), (mid, 0, RIDGE)])
roof(C, [(W, 0, EAVE), (W, L, EAVE), (mid, L, RIDGE), (mid, 0, RIDGE)])
C.rod('roof', [(mid, -.02, RIDGE + .08), (mid, L + .02, RIDGE + .08)], .10, 6)
for y in (0, L):                                 # pale boards down the gable's edges
    for x0, x1 in ((0, mid), (W, mid)):
        z = [EAVE, RIDGE]; o = -.03 if not y else .03
        e = [Vector((x0, y + o, z[0] - .14)), Vector((x1, y + o, z[1] - .14)), Vector((x1, y + o, z[1] + .10)), Vector((x0, y + o, z[0] + .10))]
        if (e[1] - e[0]).cross(e[2] - e[0]).y * (-1 if not y else 1) < 0: e.reverse()
        C.face('trim', e)
C.box('brown', (a, y0 - .05, 2.55), (b, y0, 2.68)); C.box('brown', (a, y1, 2.55), (b, y1 + .05, 2.68))
for x in (a, b - .12):
    for y in (y0 - .04, y1 - .08): C.box('brown', (x, y, DOWN), (x + .12, y + .12, 2.55))
def window(side, u0, u1, z0, z1, parts=1, door=False):
    """On the front 'f', back 'k', south 's' or north 'n' wall"""
    def slab(mat, p0, p1, q0, q1, d0, d1):
        if side == 'f': C.box(mat, (p0, y0 - d1, q0), (p1, y0 - d0, q1))
        if side == 'k': C.box(mat, (p0, y1 + d0, q0), (p1, y1 + d1, q1))
        if side == 's': C.box(mat, (a - d1, p0, q0), (a - d0, p1, q1))
        if side == 'n': C.box(mat, (b + d0, p0, q0), (b + d1, p1, q1))
    f = .08; slab('glass', u0, u1, z0, z1, 0, .025)
    for p0, p1, q0, q1 in ((u0 - f, u1 + f, z1, z1 + f), (u0 - f, u1 + f, z0 - f, z0), (u0 - f, u0, z0, z1), (u1, u1 + f, z0, z1)): slab('white', p0, p1, q0, q1, 0, .07)
    for k in range(1, parts): x = u0 + (u1 - u0) * k / parts; slab('white', x - .04, x + .04, z0, z1, 0, .06)
    slab('white', u0, u1, (z0 + z1) / 2 - .02, (z0 + z1) / 2 + .02, .02, .045)
    if door: slab('white', u0, u1, z0, z0 + .25, .02, .05)
for u0, u1 in ((2.55, 3.75), (4.2, 5.4), (5.85, 7.05), (7.8, 8.9), (9.8, 10.7)): window('f', u0, u1, 1.0, 2.38)
window('f', 13.8, 15.7, 1.25, 2.33, 2)
C.box('grey', (11.2, y0 - .42, 1.85), (12.7, y0, 3.12)); C.box('dark', (11.3, y0 - .43, 2.0), (12.1, y0 - .42, 2.95)) # (the air conditioner)
C.rod('white', [(7.6, y0 - .09, .1), (7.6, y0 - .09, 4.3), (7.6, y0 - .25, 4.38)], .055, 7)
# its sign: a pale oval with the course's name, the ball at its top right
SX, SZ, RX, RZ = 9.4, 5.08, 1.28, .62; Y = y0 - .07
ring = lambda y, k=1.: [(SX + RX * k * math.cos(t * math.tau / 40), y, SZ + RZ * k * math.sin(t * math.tau / 40)) for t in range(40)]
C.face('grey', ring(Y)); C.face('white', ring(Y - .006, .95))
r0, r1 = ring(Y), ring(y0)
for k in range(40): C.face('grey', [r0[k], r1[k], r1[(k + 1) % 40], r0[(k + 1) % 40]][::-1])
def words(text, face, x0, x1, z0, z1, y):
    cu = bpy.data.curves.new('t', 'FONT'); cu.body = text; cu.resolution_u = 2; cu.font = bpy.data.fonts.load('C:/Windows/Fonts/' + face)
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob); bpy.context.view_layer.update()
    me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); q = [v.co for v in me.vertices]
    ax, bx, ay, by = min(v.x for v in q), max(v.x for v in q), min(v.y for v in q), max(v.y for v in q)
    put = lambda v: Vector((x0 + (v.x - ax) / (bx - ax) * (x1 - x0), y, z0 + (v.y - ay) / (by - ay) * (z1 - z0)))
    for p in me.polygons:
        f = [put(me.vertices[k].co) for k in p.vertices]
        if (f[1] - f[0]).cross(f[2] - f[0]).y > 0: f.reverse()
        C.face('logo', f)
    bpy.data.objects.remove(ob)
words('MAJESTIC', 'georgia.ttf', SX - .92, SX + .92, 5.08, 5.38, Y - .012); words('Springs', 'segoepr.ttf', SX - .5, SX + .45, 4.66, 4.96, Y - .012)
C.face('ball', [(SX + .80 + .17 * math.cos(t * math.tau / 20), Y - .02, SZ + .56 + .17 * math.sin(t * math.tau / 20)) for t in range(20)])
# the long sides and the back: not in the photo but for a window and dark doors under the south eave
for u in (2.4, 5.2, 12.2, 15.0): window('s', u, u + 1.3, 1.0, 2.35)
window('s', 7.9, 10.0, .05, 2.2, 2, True)
for u in (2.2, 5.0, 12.4): window('n', u, u + 1.3, 1.0, 2.35)
for u in (3.6, 6.4, 12.5, 15.3): window('k', u, u + 1.3, 1.0, 2.35)
window('k', 9.2, 11.0, .05, 2.2, 2, True)
for x in (.45, W - .57):
    for y in (.6, 6.2, 11.7, L - .7): C.box('brown', (x, y, DOWN), (x + .12, y + .12, EAVE + .02))
# a small roof out over the north door (it shows from the air)
C.box('siding', (b, 14.6, DOWN), (b + .02, 14.62, 0)); window('n', 15.2, 16.7, .05, 2.2, 2, True)
roof(C, [(W + 2.6, 14.0, 2.45), (W + 2.6, L - .2, 2.45), (W - 1.2, L - .2, 3.05), (W - 1.2, 14.0, 3.05)])
for y in (14.15, L - .47): C.box('brown', (W + 2.35, y, DOWN), (W + 2.47, y + .12, 2.47))
C.make()

# ---------------------------------------------------------------- plants, out of leaves

def leaf(at, mat, pts, wid, fold=.0, both=True, face=None):
    """A blade along pts, wid(t) wide each side of its middle, its sides lifted by fold"""
    pts = [Vector(p) for p in pts]; n = len(pts) - 1; rows = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, n)] - pts[max(i - 1, 0)]).normalized(); s_ = t.cross(Vector((0, 0, 1)))
        s_ = s_.normalized() if s_.length > .05 else Vector((1, 0, 0))
        if face is not None: s_ = (s_ * (1 - face[1]) + Vector(face[0]) * face[1]).normalized()
        u = s_.cross(t); l, r = wid(i / n, -1), wid(i / n, 1)
        rows.append((p - s_ * l + u * fold * l, p, p + s_ * r + u * fold * r))
    for i in range(n):
        (a0, b0, c0), (a1, b1, c1) = rows[i], rows[i + 1]; v0, v1 = i / n, (i + 1) / n
        for q, uv in (([a0, b0, b1, a1], [(0, v0), (.5, v0), (.5, v1), (0, v1)]), ([b0, c0, c1, b1], [(.5, v0), (1, v0), (1, v1), (.5, v1)])):
            at.face(mat, q, uv, False)
            if both: at.face(mat, [p + Vector((0, 0, -.004)) for p in q[::-1]], uv[::-1], False)
def banana(at, x, y, h, leaves, size, turn=0, lean=(0, 0), spear=False):
    """h: how high the leaves come out"""
    foot, top = Vector((x, y, -.1)), Vector((x + lean[0], y + lean[1], h)); R0 = .055 + .035 * h
    for k in range(5):
        p, q = foot.lerp(top, k / 5), foot.lerp(top, (k + 1) / 5); r0, r1 = R0 * (1 - .10 * k), R0 * (1 - .10 * (k + 1))
        at.lathe('stem', p, [(r0, 0), (r1, (q - p).length)], 10, uvs=2); at.parts['stem'].pop()
    for k in range(leaves):
        d = turn + k * 2.4 + random.uniform(-.2, .2); up = random.uniform(.75, 1.25) * (1.25 - .75 * k / max(1, leaves - 1)); ln = size * random.uniform(.85, 1.1)
        o = Vector((math.cos(d), math.sin(d), 0)); p, e, pts = top + Vector((0, 0, -.05 * k)), up, []
        for i in range(15):
            pts.append(p.copy()); p = p + (o * math.cos(e) + Vector((0, 0, math.sin(e)))) * ln / 14; e -= (.05 + .012 * i) * (1.3 - .35 * up)
        at.rod('stem', pts[:4], .028, 5, caps=False)
        torn = {(sd, i): random.random() < (.10 + .25 * k / leaves) for sd in (-1, 1) for i in range(16)}
        w = ln * random.uniform(.145, .175)
        def wid(t, sd, w=w, torn=torn):
            if t < .16: return .02
            v = (t - .16) / .84; return max(.015, w * min(1, (v * 5) ** .6) * min(1, ((1 - v) * 3.2) ** .7) * (.45 if torn[(sd, round(t * 14))] else 1))
        leaf(at, 'leaf', pts, wid, .30)
    if spear: at.rod('leaf', [top, top + Vector((-.03, 0, size * .45)), top + Vector((-.10, 0, size * .95))], .055, 7)
def mound(at, mat, x, y, z, r, h, n, size, seedy=1):
    """A clipped or natural round bush: a dark core and leaves standing off it"""
    core = [(r * .93 * math.cos(t * math.pi / 10), h * .93 * math.sin(t * math.pi / 10)) for t in range(5)] + [(.02, h * .93)]
    at.lathe(mat, (x, y, z), core, 14); at.parts[mat].pop()
    for k in range(n):
        t, c = random.uniform(0, math.tau), random.uniform(0, 1) ** .8; s_ = math.sqrt(1 - c * c)
        o = Vector((s_ * math.cos(t), s_ * math.sin(t), c)); p = Vector((x + o.x * r, y + o.y * r, z + o.z * h)) * 1
        d = (o + Vector((random.gauss(0, .5), random.gauss(0, .5), random.gauss(0, .5) + .2))).normalized(); q = d.cross(Vector((random.gauss(0, 1), random.gauss(0, 1), .3))).normalized() * size * .42
        tri = [p - d * size * .4 - q * .3, p + q, p + d * size, p - q]
        at.face(mat, tri); at.face(mat, tri[::-1])
def fountain(at, mat, x, y, z, r, h, n):
    """An ornamental grass: blades up and over"""
    for k in range(n):
        d, e, ln = random.uniform(0, math.tau), random.uniform(.55, 1.57), random.uniform(.85, 1.15) * h * 1.35
        p, pts = Vector((x + r * .25 * math.cos(d), y + r * .25 * math.sin(d), z)), []
        for i in range(6): pts.append(p.copy()); p = p + Vector((math.cos(d) * math.cos(e) * r / h, math.sin(d) * math.cos(e) * r / h, math.sin(e))) * ln / 5; e -= .42
        leaf(at, mat, pts, lambda t, sd: .045 * (1 - t) + .008, .2, False); leaf(at, mat, [q for q in pts[::-1]], lambda t, sd: .045 * t + .008, -.2, False)
def rock(at, x, y, z, a_, b_, c_, seed_=0, turn=0):
    n, m = 12, 7; P_ = []
    for j in range(m + 1):
        ph = -math.pi / 2 + math.pi * j / m; row = []
        for i in range(n):
            t = i * math.tau / n; o = Vector((math.cos(ph) * math.cos(t), math.cos(ph) * math.sin(t), math.sin(ph))); k = 1 + .38 * noise.noise(o * 1.3 + Vector((seed_ * 7.3, 0, 0)))
            u, v = o.x * a_ * k, o.y * b_ * k; row.append(Vector((x + u * math.cos(turn) - v * math.sin(turn), y + u * math.sin(turn) + v * math.cos(turn), z + o.z * c_ * k)))
        P_.append(row)
    for j in range(m):
        for i in range(n):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            if j == 0: q.pop(1)                  # (three corners at its top and bottom)
            if j == m - 1: q.pop(2)
            at.face('rock', [P_[b_][a_ % n] for a_, b_ in q], [(a_ / n * 2, b_ / m) for a_, b_ in q], True)
def flower(at, mat, x, y, z, r, tilt=(0, -.6)):
    ax = Vector((tilt[0], tilt[1], .8)).normalized(); u = ax.cross(Vector((1, 0, 0))).normalized(); v = ax.cross(u); c = Vector((x, y, z))
    for k in range(6):
        t = k * math.tau / 6; o = u * math.cos(t) + v * math.sin(t); w = ax.cross(o) * r * .26
        q = [c, c + o * r * .55 + ax * r * .35 + w, c + o * r + ax * r * .28, c + o * r * .55 + ax * r * .35 - w]
        at.face(mat, q); at.face(mat, q[::-1])
def lily(at, x, y, z, h, blooms, mat, tilt=(0, -.6)):
    at.rod('green', [(x, y, z), (x, y, z + h)], .012, 4)
    for k in range(60):
        t = k * 2.4; zz = z + h * (.08 + .82 * k / 60); ln = .17 * (1.1 - .5 * k / 60); d = Vector((math.cos(t), math.sin(t), .25)); p = Vector((x, y, zz))
        leaf(at, 'green', [p, p + d * ln * .5, p + d * ln + Vector((0, 0, -.06))], lambda q, sd: .024 * math.sin(math.pi * min(.97, q + .12)), .1)
    for k in range(blooms):
        t = k * math.tau / max(1, blooms) + .5; r = .0 if blooms == 1 else .10; flower(at, mat, x + r * math.cos(t), y + r * math.sin(t), z + h + .03 * k, .13, (tilt[0] + .5 * math.cos(t), tilt[1] + .4 * math.sin(t)))
def bed(at, outline, z, h):
    """Mulch, heaped a little towards its middle, with a skirt into the ground"""
    n = len(outline); c = Vector((sum(p[0] for p in outline) / n, sum(p[1] for p in outline) / n, 0)); rings = []
    for k, dz in ((1, 0), (.8, .7), (.45, 1)): rings.append([Vector((c.x + (p[0] - c.x) * k, c.y + (p[1] - c.y) * k, z + h * dz)) for p in outline])
    uv = lambda q: [(p.x / 1.6, p.y / 1.6) for p in q]
    for A, B in zip(rings, rings[1:]):
        for i in range(n): q = [A[i], A[(i + 1) % n], B[(i + 1) % n], B[i]]; at.face('mulch', q, uv(q), True)
    at.face('mulch', rings[-1], uv(rings[-1]), True)
    for i in range(n): p, q = rings[0][i], rings[0][(i + 1) % n]; d = Vector((0, 0, -.7)); at.face('mulch', [p + d, q + d, q, p])
def tilt(at, sx, sy):
    """Leaned to the ground where it goes (the course's own heights there)"""
    seen = set()
    for fs in at.parts.values():
        for pts, uv, sm in fs:
            for p in pts:
                if id(p) not in seen: seen.add(id(p)); p.z += sx * p.x + sy * p.y
oval = lambda a_, b_, n=28, w=.07: [(a_ * math.cos(t * math.tau / n) * (1 + w * math.sin(3 * t * math.tau / n + 1)), b_ * math.sin(t * math.tau / n) * (1 + w * math.cos(2 * t * math.tau / n))) for t in range(n)]

# the banana bed. X right and Y away from where the photo was taken
G = Model('banana_bed'); bed(G, oval(3.6, 2.7), .04, .16)
for x, y, h, n, size, turn, sp in ((1.15, .1, 1.95, 7, 2.0, .9, False), (-1.45, -.3, 1.75, 6, 1.7, 0, True), (-.55, 1.0, 1.7, 6, 1.6, 1.8, True), (.25, .2, 1.35, 5, 1.25, 3.1, False),
                                     (-.25, .1, 1.45, 5, 1.35, 4.4, False), (-2.6, .8, 1.5, 6, 1.5, 2.2, False), (.7, 1.5, 1.2, 5, 1.2, .3, False), (-1.7, 1.6, 1.4, 5, 1.4, 5.0, False)):
    banana(G, x, y, h, n, size, turn, (random.uniform(-.1, .1), 0), sp)
for x, y, h in ((1.6, -.35, .35), (-2.2, -.6, .3), (.9, -.75, .25)): banana(G, x, y, h, 4, .75, random.uniform(0, 6))
for x, y, r in ((1.35, -1.35, .50), (2.0, -1.25, .42), (1.75, -1.75, .36)): mound(G, 'green', x, y, .06, r, r * 1.15, 260, .13)
rock(G, 2.45, -.85, .16, .62, .45, .42, 1, .4); rock(G, 2.75, -1.55, .08, .26, .20, .17, 2); rock(G, 2.95, -1.2, .06, .2, .15, .13, 3)
lily(G, -.55, -2.0, .08, .62, 4, 'pink'); lily(G, .05, -1.85, .08, .58, 2, 'pale'); lily(G, -2.55, -1.35, .08, .8, 3, 'pale'); lily(G, -2.8, -1.1, .08, .85, 2, 'pale')
for k in range(34):
    t = random.uniform(3.5, 6.0); mound(G, 'lime' if k % 3 else 'dry', 3.35 * math.cos(t), 2.5 * math.sin(t), .02, .22, .17, 34, .09)
for k in range(9):                               # the wire cage round one of them
    z = .10 + k * .105; G.rod('wire', [(-1.45 + .33 * math.cos(t * math.tau / 14), -.45 + .33 * math.sin(t * math.tau / 14), z) for t in range(15)], .0035, 3, caps=False)
for k in range(12): t = k * math.tau / 12; G.rod('wire', [(-1.45 + .33 * math.cos(t), -.45 + .33 * math.sin(t), .04), (-1.45 + .33 * math.cos(t), -.45 + .33 * math.sin(t), .95)], .0035, 3, caps=False)
tilt(G, -.0923, .0277); G.make()

# the garden along the south side: X east along the wall, Y towards it
K = Model('clubhouse_garden'); out = oval(6.6, 1.75, 40, .05); bed(K, out, .06, .16)
for k in range(58):
    t = k / 58 * math.tau
    if math.sin(t) > .45: continue
    rock(K, 6.55 * math.cos(t), 1.72 * math.sin(t), .10 + .05 * (k % 2), random.uniform(.24, .40), .17, .11, k, t + math.pi / 2)
mound(K, 'wine', 5.3, .1, .08, 1.35, 1.45, 900, .16); mound(K, 'green', 1.6, .55, .08, 1.05, 1.95, 800, .17); mound(K, 'green', -4.6, .4, .08, .8, 1.1, 420, .15)
for x, y in ((2.6, -.8), (3.1, -1.05), (1.9, -.95), (1.2, -1.0), (-.2, -.9), (-1.6, -.8), (-2.8, -.7), (-3.6, -.8)):
    mound(K, 'lime', x, y, .08, .42, .48, 130, .12)
    for k in range(34): t, r = random.uniform(0, 6.28), random.uniform(0, .4); flower(K, 'yellow', x + r * math.cos(t), y + r * math.sin(t), .60 - r * .35 + random.uniform(0, .08), .055, (0, 0))
for x, y, m_ in ((.2, -.6, 'pink'), (-2.2, 0, 'pink'), (-1.2, .3, 'pale')): mound(K, 'green', x, y, .08, .35, .4, 90, .11); [flower(K, m_, x + random.uniform(-.3, .3), y + random.uniform(-.3, .3), .52, .07, (0, 0)) for _ in range(14)]
tilt(K, -.0382, .1033); K.make()
T = Model('fountain_grass'); fountain(T, 'grassy', 0, 0, 0, 1.0, 1.25, 620); T.lathe('green', (0, 0, 0), [(.45, 0), (.55, .3), (.38, .6), (.02, .75)], 10); T.make()

for m in (C, G, K, T): m.export('objects')

# ---------------------------------------------------------------- to look at

sc = bpy.context.scene
bpy.ops.mesh.primitive_plane_add(size=300); bpy.context.object.data.materials.append(material('lawn', colour=(.10, .17, .05), rough=1)); bpy.context.object.name = 'Lawn (only for looking)'
sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 3; sun.rotation_euler = (math.radians(45), 0, math.radians(-35)); sc.collection.objects.link(sun)
sc.world = bpy.data.worlds.new('W'); sc.world.use_nodes = True
bg = sc.world.node_tree.nodes.get('Background') or sc.world.node_tree.nodes.new('ShaderNodeBackground'); bg.inputs[0].default_value = (.45, .6, .85, 1); bg.inputs[1].default_value = .8
cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera')); sc.collection.objects.link(cam); sc.camera = cam
sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'
K.obs[-1].location = (-2.3, 9.0, 0); K.obs[-1].rotation_euler = (0, 0, -math.pi / 2)
G.obs[-1].location = (-60, 0, 0); T.obs[-1].location = (-4, -2.5, 0)
def shot(name, at, to, mm, size):
    cam.location = at; cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler(); cam.data.lens = mm
    sc.render.resolution_x, sc.render.resolution_y = size; sc.render.filepath = os.path.join(WORK, name + '.png'); bpy.ops.render.render(write_still=True)
if '--no-pictures' not in sys.argv:
    shot('club_photo', (-49, -27, 1.2), (6, 3, 3), 62, (1500, 700))
    shot('club_back', (38, 42, 12), (10, 9, 2), 45, (1100, 650))
    shot('bed_photo', (-59.6, -5.6, .9), (-59.7, 0, 1.75), 28, (1300, 900))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(WORK, 'majestic_clubhouse.blend')); print('DONE')
