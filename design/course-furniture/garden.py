# The planting of walls and beds (OTGCourseTrees.cpp BuildBeds), in build_furniture.py's own names. Each plant is 1 m across,
# its foot at 0, and is drawn at its own size. 'petal' is in the instance's own colour (the shade the tint), everything else as coloured.
mat('petal', (1, 1, 1), .6, kind=6); mat('foliage', (.040, .100, .022), .62); mat('stem', (.060, .110, .030), .7); mat('inside', (.010, .022, .007), .95); mat('mulch', (.034, .020, .012), .97)
Z3 = Vector((0, 0, 1))
def blade(m, P, N, tint):
    """a flat piece, its normals given (the material is two-sided)"""
    add(m, [tuple(p) for p in P], [tuple(Vector(n).normalized()) for n in N], [list(range(len(P)))], [(p[0], p[1]) for p in P], tint)
def many(n, lo=12): return max(lo, int(round(n * max(Q, .12))))
def grown(): return 1 / math.sqrt(max(Q, .12))                       # (fewer pieces, each bigger: as full from afar)
def dome(n, R, rx, rz, z0=0., low=.0, rough=.10):
    """points over a mound, evenly spread: where, and which way is out"""
    for k in range(n):
        h = low + (1 - low) * (k + .5) / n; a = k * 2.39996 + R.uniform(-.3, .3); r = math.sqrt(max(0, 1 - h * h)); s = 1 + R.uniform(-rough, rough * .6)
        yield Vector((rx * r * math.cos(a) * s, rx * r * math.sin(a) * s, z0 + rz * h * s)), Vector((r * math.cos(a) / rx, r * math.sin(a) / rx, h / rz)).normalized()
def leaf(m, c, out, size, R, tint, wide=.42, lift=.55, flat=0.):
    """one leaf from c, leaning out and up (flat: lying along the mound, so none of the inside shows)"""
    t = (out * (1 - lift) + Z3 * lift * .7 + Vector(R.uniform(-.7, .7, 3))).normalized(); t = (t - out * t.dot(out) * flat).normalized(); s = t.cross(out if abs(t.dot(out)) < .95 else Vector((1, .2, 0))).normalized(); n = (out + Z3 * .35).normalized()
    blade(m, [c, c + t * size * .5 - s * size * wide * .5, c + t * size, c + t * size * .5 + s * size * wide * .5], [n] * 4, tint)
def bloom(c, n, rad, R, petals=5):
    n = (n + Vector(R.uniform(-.35, .35, 3))).normalized(); u = n.orthogonal().normalized(); w = n.cross(u); v = R.uniform(.72, 1.); q0 = R.uniform(0, 6.28); petals = petals if Q > .2 else 4
    for j in range(petals):
        q = q0 + j * 2 * math.pi / petals; d = u * math.cos(q) + w * math.sin(q); s = n.cross(d); wd = math.sin(math.pi / petals) * 1.25
        blade('petal', [c, c + d * rad * .75 - s * rad * wd * .8 + n * rad * .22, c + d * rad + n * rad * .12, c + d * rad * .75 + s * rad * wd * .8 + n * rad * .22], [n, (n - s * .3), (n + d * .4), (n + s * .3)], v * R.uniform(.9, 1.))
    if Q > .4: blade('stamen', [c + n * rad * .16 + (u * math.cos(t) + w * math.sin(t)) * rad * .2 for t in (0, 2.09, 4.19)], [n] * 3, 1.)
def mulch(r=.62):
    lathe('mulch', [(r, -.16), (r * .96, .004), (r * .72, .030), (r * .3, .044), (0, .046)], None, max(12, seg(24, 12)), 60)
def flowers():
    """a mound of bedding flowers: petunias, begonias, impatiens"""
    R = np.random.RandomState(11); g = grown(); mulch()
    for c, o in dome(many(620, 70), R, .47, .40, .03, rough=.16): leaf('foliage', c * .93, o, .115 * g, R, R.uniform(.55, 1.45))
    for c, o in dome(many(190, 34), R, .49, .44, .05, rough=.10): bloom(c, o, .050 * g, R)
def spikes():
    """upright flower spikes over leaves: salvia, lavender, lupins"""
    R = np.random.RandomState(12); g = grown(); mulch()
    for c, o in dome(many(420, 60), R, .44, .34, .02, rough=.2): leaf('foliage', c * .9, o, .15 * g, R, R.uniform(.6, 1.5), .28, .8)
    for k in range(many(46, 12)):
        a, r = k * 2.39996, .40 * math.sqrt((k + .5) / many(46, 12)); b = Vector((r * math.cos(a), r * math.sin(a), .16)); d = (Z3 + Vector((math.cos(a), math.sin(a), 0)) * r * .55 + Vector(R.uniform(-.08, .08, 3))).normalized(); L = R.uniform(.46, .70); s = d.orthogonal().normalized(); w = .006 * g
        blade('stem', [b - s * w, b + s * w, b + d * L + s * w * .5, b + d * L - s * w * .5], [s.cross(d)] * 4, 1.)
        for j in range(max(4, int(22 * max(Q, .2)))):
            f = (j + .5) / max(4, int(22 * max(Q, .2))); q = j * 2.4 + a; e = s * math.cos(q) + d.cross(s) * math.sin(q); c = b + d * L * (.34 + .66 * f); z = (.046 * (1 - f * .65)) * g; t = d.cross(e); v = R.uniform(.7, 1.)
            blade('petal', [c, c + e * z - t * z * .5 + d * z * .3, c + e * z * 1.1 + d * z * .9, c + e * z + t * z * .5 + d * z * .3], [e] * 4, v)
def grass():
    """a fountain of ornamental grass, its blades in the instance's colour"""
    R = np.random.RandomState(13); g = grown()
    for k in range(many(520, 80)):
        a = k * 2.39996; lean = R.uniform(.10, 1.) ** .8; L = R.uniform(.62, 1.0); w = .0065 * g; o = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-o.y, o.x, 0)); b = o * .13 * math.sqrt(R.uniform(0, 1)); v = R.uniform(.55, 1.)
        p = [b, b + o * .20 * lean * L + Z3 * .40 * L, b + o * .44 * lean * L + Z3 * (.78 - .20 * lean) * L, b + o * .72 * lean * L + Z3 * (.96 - .58 * lean) * L]; n = [(o * .6 + Z3 * .6)] * 2
        for i, (w0, w1) in enumerate(((w, w), (w, w * .8), (w * .8, .0006))): blade('petal', [p[i] - s * w0, p[i] + s * w0, p[i + 1] + s * w1, p[i + 1] - s * w1], n * 2, v * (.62 + .19 * i))
def shrub(blossom=False):
    """a dense round shrub; in leaf its leaves are the instance's colour, in blossom its flowers"""
    R = np.random.RandomState(14); g = grown(); m = 'foliage' if blossom else 'petal'
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=2 if Q > .2 else 1, radius=1)          # (dark inside, so nothing shows through)
    add_bm('inside', bm, Matrix.Translation((0, 0, .40)) @ Matrix.Diagonal((.39, .39, .37, 1)), 80)
    for c, o in dome(many(1500, 130), R, .48, .47, .38, low=-.72, rough=.11): leaf(m, c * .97, o, .085 * g, R, R.uniform(.45, 1.) if not blossom else R.uniform(.5, 1.3), .62, .35, .8)
    if blossom:
        for c, o in dome(many(260, 44), R, .50, .49, .39, low=-.45, rough=.07): bloom(c, o, .050 * g, R)
PIECES = {'BedFlowers': flowers, 'BedSpikes': spikes, 'BedGrass': grass, 'BedShrub': shrub, 'BedBlossom': lambda: shrub(True)}
PLACES = {'BedFlowers': (0, -2.4, 0), 'BedSpikes': (0, -1.2, 0), 'BedGrass': (0, 0, 0), 'BedShrub': (0, 1.2, 0), 'BedBlossom': (0, 2.4, 0)}
MATS['petal'][0].node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.75, .05, .20, 1)
NUMBERS = []; COPIES = []
VIEWS = {'plants': ((5.4, 0, 1.9), (0, 0, .35), 38)}
