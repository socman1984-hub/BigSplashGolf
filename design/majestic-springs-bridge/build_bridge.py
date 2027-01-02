# The wooden bridge at Majestic Springs' creek by (266, -215), its rails and supports (the deck is the game's
# own bridge, bridges.json, which the ball rolls on), the bed with the old plow, and the stones round the
# sycamores past the creek. From one photo and the aerial (28 Dec 2026). The trees are the game's own.
#   blender --background --factory-startup --python build_bridge.py -- <mod folder> <work folder> [--no-pictures]
import bpy, math, os, random, sys
import numpy as np
from mathutils import Vector, noise
MOD, WORK = sys.argv[sys.argv.index('--') + 1:][:2]
random.seed(5); rng = np.random.default_rng(5)
os.makedirs(os.path.join(WORK, 'textures'), exist_ok=True)
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
HERE = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(HERE, '..', 'majestic-springs-barn', 'kit.py'), encoding='utf8').read())
P['timber'] = picture('timber', wood((.15, .058, .034), (.29, .125, .072)))
P['sleeper'] = picture('sleeper', wood((.16, .13, .09), (.30, .25, .18)))
P['mulch'] = picture('mulch', mix((.030, .014, .005), (.110, .048, .019), fbm(512, 512, 40, 60, 3)))
P['rock'] = picture('sandstone', mix((.30, .24, .17), (.60, .52, .40), fbm(512, 512, 6, 9, 6)))
P['rust'] = picture('rust', mix((.10, .032, .016), (.33, .115, .048), fbm(512, 512, 14, 14, 6)))
for k, r in (('timber', .85), ('sleeper', .9), ('mulch', 1), ('rock', .95), ('rust', .8)): M[k] = material(k, k, rough=r)
for n, c in (('gold', (.44, .40, .035)), ('goldlight', (.62, .56, .09)), ('box', (.10, .19, .035)), ('concrete', (.25, .23, .20)), ('greyrock', (.12, .12, .13))): M[n] = material(n, colour=c, rough=.9)

# ---------------------------------------------------------------- the rails: X from the bridge's A to its B

L, YA, YB, RISE, HALF = 26.72, .384, -.384, .9, 1.30        # (heights over the middle of the line between its ends)
deck = lambda x: YA + (YB - YA) * (x / L + .5) + RISE * 4 * (x / L + .5) * (.5 - x / L)
def beam(at, mat, p, q, w, h, up=(0, 0, 1)):
    """A squared timber from p to q, w across and h deep"""
    p, q = Vector(p), Vector(q); d = (q - p).normalized(); s = d.cross(Vector(up)).normalized(); u = s.cross(d)
    c = [[e + s * a * w / 2 + u * b * h / 2 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for e in (p, q)]
    mid = (p + q) / 2
    for f in (c[0], c[1], *[[c[0][k], c[0][(k + 1) % 4], c[1][(k + 1) % 4], c[1][k]] for k in range(4)]):
        f = [Vector(v) for v in f]; n = (f[1] - f[0]).cross(f[2] - f[0])
        if n.dot(sum(f, Vector()) / 4 - mid) < 0: f.reverse()
        at.flat(mat, f, 1.2, d)
def rail(name, side):
    R = Model(name); y = side * HALF; n = 28; X = lambda k: -L / 2 + .12 + (L - .24) * k / n
    for k in range(n):
        a, b = X(k), X(k + 1); za, zb = deck(a), deck(b)
        beam(R, 'timber', (a, y, za + 1.12), (b, y, zb + 1.12), .24, .06)                         # the cap
        beam(R, 'timber', (a, y, za + 1.02), (b, y, zb + 1.02), .07, .14)                         # top chord
        beam(R, 'timber', (a, y + side * .02, za - .12), (b, y + side * .02, zb - .12), .10, .34)  # the beam under it
        p, q = ((a, y, za + .08), (b, y, zb + .96)) if k % 2 else ((a, y, za + .96), (b, y, zb + .08))
        beam(R, 'timber', p, q, .05, .11, (0, 1, 0))
    for k in range(n + 1):
        x = X(k); end = k in (0, n); w = .20 if end else .10
        beam(R, 'timber', (x, y, deck(x) - (.9 if end else .28)), (x, y, deck(x) + 1.09), w, w, (0, 1, 0))
        if k % 4 == 2: beam(R, 'timber', (x, y + side * .75, deck(x) - .22), (x, y + side * .06, deck(x) + .9), .08, .08); beam(R, 'timber', (x, y, deck(x) - .24), (x, y + side * .82, deck(x) - .24), .08, .10)
    for x in (-5.2, 0, 5.2):                      # legs down into the creek's bed, on blocks
        beam(R, 'timber', (x, y - side * .1, -2.3), (x, y - side * .1, deck(x) - .25), .22, .22, (0, 1, 0))
        R.box('concrete', (x - .4, y - .3, -2.6), (x + .4, y + .3, -1.35))
    R.make(); return R
LEFT, RIGHT = rail('bridge_rail_left', 1), rail('bridge_rail_right', -1)

# ---------------------------------------------------------------- stones, bushes, the plow

def rock(at, x, y, z, a_, b_, c_, seed_=0, turn=0, mat='rock', rough=.5):
    n, m = 14, 8; Q = []
    for j in range(m + 1):
        ph = -math.pi / 2 + math.pi * j / m; row = []
        for i in range(n):
            t = i * math.tau / n; o = Vector((math.cos(ph) * math.cos(t), math.cos(ph) * math.sin(t), math.sin(ph))); s = Vector((seed_ * 7.3, seed_ * 1.9, 0))
            sq = max(abs(o.x), abs(o.y), abs(o.z)) ** -.45             # (towards a block: they're split sandstone)
            k = sq * (1 + rough * .5 * noise.noise(o * 1.2 + s) + rough * .22 * noise.noise(o * 3.1 + s)); u, v = o.x * a_ * k, o.y * b_ * k
            row.append(Vector((x + u * math.cos(turn) - v * math.sin(turn), y + u * math.sin(turn) + v * math.cos(turn), z + o.z * c_ * k)))
        Q.append(row)
    for j in range(m):
        for i in range(n):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            if j == 0: q.pop(1)
            if j == m - 1: q.pop(2)
            at.face(mat, [Q[b][a % n] for a, b in q], [(a / n * 2, b / m) for a, b in q], True)
def bush(at, mats, x, y, z, r, h, n, size):
    """Fine sprays standing off a dark heart"""
    at.lathe(mats[0], (x, y, z), [(r * .8 * math.cos(t * math.pi / 10), h * .85 * math.sin(t * math.pi / 10)) for t in range(5)] + [(.02, h * .85)], 12); at.parts[mats[0]].pop()
    for k in range(n):
        t, c = random.uniform(0, math.tau), random.random() ** .8; s = math.sqrt(1 - c * c); o = Vector((s * math.cos(t), s * math.sin(t), c)); f = random.uniform(.72, 1.06)
        p = Vector((x + o.x * r * f, y + o.y * r * f, z + o.z * h * f)); d = (o + Vector((random.gauss(0, .35), random.gauss(0, .35), random.uniform(-.1, .5)))).normalized(); w = d.cross(Vector((random.gauss(0, 1), random.gauss(0, 1), .2))).normalized() * size * .17
        q = [p - d * size * .3 - w * .4, p + d * size * .25 + w, p + d * size, p + d * size * .25 - w]; m_ = random.choice(mats[1:]); at.face(m_, q); at.face(m_, q[::-1])
def bed(at, outline, h):
    n = len(outline); c = Vector((sum(p[0] for p in outline) / n, sum(p[1] for p in outline) / n, 0)); uv = lambda q: [(p.x / 1.6, p.y / 1.6) for p in q]
    rings = [[Vector((c.x + (p[0] - c.x) * k, c.y + (p[1] - c.y) * k, z)) for p in outline] for k, z in ((1, .03), (.8, h * .7), (.45, h))]
    for A, B in zip(rings, rings[1:]):
        for i in range(n): q = [A[i], A[(i + 1) % n], B[(i + 1) % n], B[i]]; at.face('mulch', q, uv(q), True)
    at.face('mulch', rings[-1], uv(rings[-1]), True)
    for i in range(n): p, q = rings[0][i], rings[0][(i + 1) % n]; d = Vector((0, 0, -.6)); at.face('mulch', [p + d, q + d, q, p])
def tilt(at, sx, sy):
    seen = set()
    for fs in at.parts.values():
        for pts, uv, sm in fs:
            for p in pts:
                if id(p) not in seen: seen.add(id(p)); p.z += sx * p.x + sy * p.y
oval = lambda a, b, n=30: [(a * math.cos(t * math.tau / n) * (1 + .06 * math.sin(3 * t * math.tau / n)), b * math.sin(t * math.tau / n)) for t in range(n)]

G = Model('plow_garden'); bed(G, oval(3.9, 2.1), .14)
# split sandstone along its front, two big ones at its right end, more along the back
for k, (x, y, a, b, c, m_) in enumerate(((-3.1, -1.75, .55, .35, .36, 'rock'), (-2.1, -1.95, .28, .24, .22, 'rock'), (-1.55, -2.0, .2, .18, .13, 'rock'), (-.75, -2.0, .32, .24, .19, 'greyrock'), (.05, -1.95, .46, .30, .23, 'rock'), (.95, -1.8, .40, .28, .20, 'rock'),
        (1.95, -1.55, .55, .40, .32, 'rock'), (2.75, -.95, .50, .42, .44, 'rock'), (-3.7, -.9, .34, .28, .24, 'rock'), (-2.4, 1.75, .6, .34, .26, 'rock'), (-1.0, 1.95, .75, .34, .24, 'rock'), (.6, 1.9, .5, .3, .2, 'rock'))):
    rock(G, x, y, .06 + c * .45, a, b, c, k + 1, random.uniform(-.25, .25), m_)
bush(G, ('box', 'gold', 'goldlight', 'goldlight'), 1.15, .35, .08, .85, 1.35, 2600, .19)
bush(G, ('box', 'box', 'gold'), -3.0, .15, .08, .62, .85, 700, .15)
bush(G, ('box', 'box'), -2.3, 1.1, .08, .7, .75, 700, .16)
# the old plow: its beam curving down to the share, a coulter wheel, the handle's stub
z = .16; path = [(-2.15, -.55, .86), (-1.9, -.55, .90), (-1.2, -.55, .92), (-.55, -.55, .90), (-.25, -.55, .80), (-.10, -.55, .60), (-.08, -.55, .36), (-.2, -.55, .16)]
for p, q in zip(path, path[1:]): beam(G, 'rust', (p[0], p[1], p[2] + z), (q[0], q[1], q[2] + z), .07, .13, (0, 1, 0))
G.rod('rust', [(-1.05, -.68, z + .30), (-1.05, -.60, z + .30)], .30, 22); G.rod('rust', [(-1.05, -.76, z + .30), (-1.05, -.50, z + .30)], .06, 10)
G.rod('rust', [(-1.05, -.5, z + .3), (-1.32, -.5, z + .42), (-1.32, -.52, z + .62), (-1.15, -.55, z + .9), (-1.15, -.55, z + 1.13)], .025, 6)
beam(G, 'rust', (-2.3, -.7, z + .86), (-2.3, -.4, z + .86), .05, .16); beam(G, 'rust', (-.75, -.55, z + .12), (.35, -.62, z + .20), .06, .10)
for i in range(8):                               # the share and mouldboard, a twisted plate
    f = lambda t: (Vector((-.75 + 1.35 * t, -.62 - .16 * math.sin(t * 2.2), z - .02 + .06 * t)), Vector((-.55 + 1.2 * t, -.50 - .30 * t * t, z + .10 + .34 * math.sin(t * 2.4))))
    (a, b), (c, d) = f(i / 8), f((i + 1) / 8); q = [a, c, d, b]; G.face('rust', q, [(0, 0), (.3, 0), (.3, .3), (0, .3)], True); G.face('rust', [v + Vector((0, .012, 0)) for v in q[::-1]], [(0, 0), (.3, 0), (.3, .3), (0, .3)], False)
beam(G, 'sleeper', (2.9, -1.2, .10), (4.9, -3.1, -.34), .16, .16)                                    # the timber towards the bridge
SLOPES = {'plow_garden': (SX1, SY1), 'tree_garden': (SX2, SY2)} if 'SX1' in globals() else eval(open(os.path.join(HERE, 'slopes.txt')).read())
tilt(G, *SLOPES['plow_garden']); G.make()

T = Model('tree_garden'); bed(T, oval(4.5, 1.35), .10)
for k in range(17):
    t = math.pi * (1 + (k + .5) / 17); rock(T, 4.5 * math.cos(t), 1.4 * math.sin(t), .10, random.uniform(.24, .42), .2, random.uniform(.13, .22), k + 20, random.uniform(-.3, .3), 'greyrock' if k % 6 == 5 else 'rock')
for x, y, r, h in ((-1.6, .3, .5, .55), (-.3, .1, .4, .4), (.9, .4, .5, .6), (3.4, .1, .42, .5)): bush(T, ('box', 'box', 'box', 'gold'), x, y, .05, r, h, 380, .15)
T.box('timber', (1.5, -.75, 0), (1.6, -.65, 1.0)); T.box('timber', (1.2, -.78, .75), (1.9, -.74, 1.05))
tilt(T, *SLOPES['tree_garden']); T.make()
for m in (LEFT, RIGHT, G, T): m.export('objects')

# ---------------------------------------------------------------- to look at
sc = bpy.context.scene; sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 3; sun.rotation_euler = (math.radians(45), 0, math.radians(-35)); sc.collection.objects.link(sun)
sc.world = bpy.data.worlds.new('W'); sc.world.use_nodes = True; bg = sc.world.node_tree.nodes.get('Background') or sc.world.node_tree.nodes.new('ShaderNodeBackground'); bg.inputs[0].default_value = (.45, .6, .85, 1); bg.inputs[1].default_value = .8
cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera')); sc.collection.objects.link(cam); sc.camera = cam; sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'
G.obs[-1].location = (-20, 30, 0); T.obs[-1].location = (0, 30, 0)
def shot(name, at, to, mm, size):
    cam.location = at; cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler(); cam.data.lens = mm
    sc.render.resolution_x, sc.render.resolution_y = size; sc.render.filepath = os.path.join(WORK, name + '.png'); bpy.ops.render.render(write_still=True)
if '--no-pictures' not in sys.argv:
    shot('bridge', (-21, -6, 3), (-4, 0, .3), 32, (1100, 600)); shot('plow', (-19.5, 23.5, 1.7), (-19.7, 30, .5), 32, (1100, 600))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(WORK, 'majestic_bridge.blend')); print('DONE')
