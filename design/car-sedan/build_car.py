# The Big Splash cars, for courses' car parks, made whole by this script from the shapes in bodies.py.
# blender --background --factory-startup --python build_car.py -- <work folder> [--body sedan|suv|pickup|coupe|supercar|roadster|hatchback|minivan|van] [--mod <mod folder>] [--shots a,b] [--color name]
# Front faces -Y (glTF's front), metres, wheels on z = 0.
# How: a coarse cage is subdivided into one smooth shell; windows, lamps, doors and gaps are then cut into the
# shell's triangles along outlines drawn from the side, front or top, so everything follows the same surface.
import bpy, bmesh, sys, os, math
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

A = sys.argv[sys.argv.index('--') + 1:]
WORK = A[0]
opt = lambda k, d=None: A[A.index(k) + 1] if k in A else d
LOD = int(opt('--lod', 0))        # 0 the whole car; 1-4 simpler ones, for the game's own cars further off (--game <folder>)
SHOTS = [s for s in (opt('--shots') or '').split(',') if s]
COLORS = {  # base colour (linear), metallic, roughness
    'blue': ((.012, .045, .13), .40, .17), 'silver': ((.42, .43, .44), .50, .20),
    'white': ((.70, .70, .68), .0, .16), 'red': ((.23, .008, .010), .25, .16),
    'graphite': ((.035, .038, .042), .45, .18)}
SHOW = opt('--color', 'blue')
bpy.ops.wm.read_factory_settings(use_empty=True)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bodies import BODIES
BODY = opt('--body', 'sedan'); B = BODIES[BODY]
AXF, AXR, WR, ARCH_R, ARCH_Z, OUT = B.AXF, B.AXR, B.WR, B.ARCH_R, B.ARCH_Z, B.OUT
SHIFT = [0., 0., 0., 1.]          # added to everything while the cabin is made, and how squashed it is

# ---------------------------------------------------------------- materials
MATS = {}
def mat(name, rgb, metal=0., rough=.5, alpha=1., glow=None, power=1., coat=0.):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Metallic'].default_value = metal
    b.inputs['Roughness'].default_value = rough; b.inputs['Alpha'].default_value = alpha
    b.inputs['Coat Weight'].default_value = coat; b.inputs['Coat Roughness'].default_value = .03
    if glow: b.inputs['Emission Color'].default_value = (*glow, 1); b.inputs['Emission Strength'].default_value = power
    if alpha < 1:
        m.surface_render_method = 'BLENDED'
    m.use_backface_culling = alpha >= 1
    MATS[name] = m; return m
c = COLORS[SHOW]
mat('paint', c[0], c[1], c[2], coat=1.)
mat('glass', (.012, .016, .017), 0, .03, .62)
mat('lens', (.10, .11, .12), 0, .03, .12)
mat('redlens', (.30, .004, .006), 0, .05, .72)
mat('gloss', (.006, .006, .007), 0, .12)
mat('black', (.012, .012, .013), 0, .62)
mat('gap', (.002, .002, .002), 0, .9)
mat('chrome', (.66, .67, .68), .65, .14)
mat('rim', (.50, .51, .53), .35, .28)      # little metal: the game's grey skies turn true metal black
mat('rimdark', (.05, .051, .054), .3, .38)
mat('steel', (.30, .30, .30), .4, .38)
mat('caliper', (.05, .05, .055), .3, .45)
mat('tyre', (.011, .011, .012), 0, .82)
mat('housing', (.018, .019, .021), .3, .35)
mat('led', (.9, .93, 1.), 0, .3, glow=(.85, .92, 1.), power=1.0)
mat('redled', (.5, .01, .01), 0, .3, glow=(1., .02, .015), power=.9)
mat('amber', (.45, .13, .01), 0, .3)
mat('cloth', (.045, .043, .042), 0, .8)
mat('trim', (.020, .020, .021), 0, .7)
mat('plate', (.72, .74, .76), 0, .4)
mat('ink', (.012, .03, .11), 0, .5)
mat('mirror', (.75, .77, .8), 1., .03)
mat('seat', (.50, .41, .29), 0, .55); mat('canopy', (.74, .73, .69), 0, .32); mat('bag', (.012, .075, .030), 0, .5)      # the golf cart's (build_cart.py)

mat('badge', (1, 1, 1), 0, .14)                              # the Big Splash logo: logo.png, from docs/img/logo.svg
nt = MATS['badge'].node_tree; pic = nt.nodes.new('ShaderNodeTexImage'); pic.image = bpy.data.images.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'logo.png')); pic.image.pack()
nt.links.new(pic.outputs[0], next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED').inputs['Base Color'])
BADGE_UV = []
PARTS = {k: ([], [], []) for k in MATS}      # vertices, normals, faces by material
DRIVE = '--drive' in A                       # the car in pieces: body, a wheel that rolls, and what steers but doesn't roll
PIECE = ['Body']; PIECES = {}                # (each piece's own PARTS; the wheels' pivots are the middles of the axles)
def add(m, V, N, F):
    if LOD >= 2 and m in ('cloth', 'trim', 'lens', 'redlens', 'ink', 'steel', 'caliper', 'mirror'): return     # (its windows are solid by then)
    to = PARTS if PIECE[0] == 'Body' or not DRIVE else PIECES.setdefault(PIECE[0], {k: ([], [], []) for k in MATS})
    pv, pn, pf = to[m]; o = len(pv)
    pv.extend((a + SHIFT[0], b + SHIFT[1], .30 + (c - .30) * SHIFT[3] + SHIFT[2] if SHIFT[3] != 1 else c + SHIFT[2]) for a, b, c in V); pn.extend(map(tuple, N)); pf.extend(tuple(i + o for i in f) for f in F)
def add_bm(m, bm, M=None, smooth=40., mirror=False):
    """a bmesh, with smooth normals except over edges sharper than `smooth` degrees"""
    if M is not None: bm.transform(M)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    lim = math.cos(math.radians(smooth)); V, N, F = [], [], []
    for f in bm.faces:
        ids = []
        for l in f.loops:
            n = Vector()
            for g in l.vert.link_faces:
                if g.normal.dot(f.normal) >= lim: n += g.normal * g.calc_area()
            ids.append(len(V)); V.append(l.vert.co[:]); N.append((n.normalized() if n.length > 1e-12 else f.normal)[:])
        F.append(ids)
    add(m, V, N, F)
    if mirror: add(m, [(-a, b, c) for a, b, c in V], [(-a, b, c) for a, b, c in N], [f[::-1] for f in F])
    bm.free()
def rbox(m, size, loc, rot=(0, 0, 0), r=.02, seg=2, mirror=False, taper=None):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
        if taper and v.co.z > 0: v.co.x *= taper[0]; v.co.y *= taper[1]
    if r: bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(r, min(size) * .49), segments=seg, profile=.5, affect='EDGES')
    add_bm(m, bm, Matrix.Translation(loc) @ Euler(rot).to_matrix().to_4x4(), 50, mirror)
def lathe(m, prof, M, seg=48, smooth=35., mirror=False):
    """profile of (radius, along x) turned about the x axis"""
    if LOD: seg = max(6, seg // (2 if LOD == 1 else 3))
    bm = bmesh.new(); rings = []
    for r, x in prof:
        if r < 1e-6: rings.append([bm.verts.new((x, 0, 0))] * seg)
        else: rings.append([bm.verts.new((x, r * math.cos(a), r * math.sin(a))) for a in np.linspace(0, 2 * math.pi, seg, endpoint=False)])
    for p, q in zip(rings, rings[1:]):
        for i in range(seg):
            f = list(dict.fromkeys([p[i], p[(i + 1) % seg], q[(i + 1) % seg], q[i]]))
            if len(f) > 2: bm.faces.new(f)
    add_bm(m, bm, M, smooth, mirror)
def tube(m, pts, r, seg=8, mirror=False, flat=1.):
    if LOD: seg = 4 if LOD == 1 else 3; pts = pts[::2] + ([pts[-1]] if len(pts) % 2 == 0 else [])
    if LOD >= 2 and r < .008: return
    bm = bmesh.new(); rings = []; P = [Vector(p) for p in pts]
    for i, p in enumerate(P):
        t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        s = t.cross(Vector((0, 0, 1)));  s = s.normalized() if s.length > 1e-4 else Vector((1, 0, 0)); u = s.cross(t)
        rings.append([bm.verts.new(p + s * r * math.cos(a) + u * r * flat * math.sin(a)) for a in np.linspace(0, 2 * math.pi, seg, endpoint=False)])
    for p, q in zip(rings, rings[1:]):
        for i in range(seg): bm.faces.new((p[i], p[(i + 1) % seg], q[(i + 1) % seg], q[i]))
    bm.faces.new(rings[0]); bm.faces.new(rings[-1])
    add_bm(m, bm, None, 50, mirror)

# ---------------------------------------------------------------- the shell's cage
ROWS = B.ROWS
C = 7
def row_pts(r):
    yc, zc, y4, x4, z4, y6, x6, z6, y7, x7, z7 = r; out = []
    for t in (0, .36, .70, .93, 1.): out.append((x4 * t, yc + (y4 - yc) * t * t, zc + (z4 - zc) * t ** 2.4))
    out.append(((x4 + x6) / 2 + .018 * min(1, abs(z4 - z6) / .2), (y4 + y6) / 2, (z4 + z6) / 2 + (.004 if abs(z4 - z6) < .06 else .008)))
    out += [(x6, y6, z6), (x7, y7, z7)]
    return out
grid = [row_pts(r) for r in ROWS]; NR = len(grid)
ring = [(0, c) for c in range(C + 1)] + [(r, C) for r in range(1, NR)] + [(NR - 1, c) for c in range(C - 1, -1, -1)]
gauss = lambda d, w: math.exp(-(d / w) ** 2)
bands = []
for i, (r, c) in enumerate(ring):
    x, y, z = grid[r][c]
    if i < C: w = 'F'; k = (max(0, c - 4) / 3) * .55
    elif i > len(ring) - 1 - C: w = 'R'; k = (max(0, c - 4) / 3) * .55
    else: w = 'S'; k = 1; e = min(r, NR - 1 - r); k = [.72, .90, 1.][min(e, 2)]
    # outward in plan, from the neighbours along the ring
    a = grid[ring[max(i - 1, 0)][0]][ring[max(i - 1, 0)][1]]; b = grid[ring[min(i + 1, len(ring) - 1)][0]][ring[min(i + 1, len(ring) - 1)][1]]
    t = Vector((b[0] - a[0], b[1] - a[1])); n = Vector((t.y, -t.x)).normalized()
    if i in (0, len(ring) - 1): n = Vector((0, -1 if i == 0 else 1))
    end = B.FRONT if y < 0 else B.REAR; end_top = ROWS[0 if y < 0 else -1][1]
    col = []
    for j in range(6):
        ed, ez = end[j]; ez = z - (end_top - ez) * (z - B.BASE[0]) / (end_top - B.BASE[0])
        sd, sf = B.SIDE[j]; sz = z - sf * (z - B.BASE[1])
        flare = (B.FLARE[0] * gauss(y - AXF, .36) + B.FLARE[1] * gauss(y - AXR, .40)) * (0, .55, 1, 1, .7, 0)[j]
        d = ed * (1 - k) + (sd + flare) * k; zz = ez * (1 - k) + sz * k
        col.append((max(0, x + n.x * d) if i not in (0, len(ring) - 1) else 0., y + n.y * d, zz))
    bands.append(col)

bm = bmesh.new(); cr = bm.edges.layers.float.new('crease_edge')
half = {}
def vert(key, p, s):
    p = (p[0] * s, p[1], p[2]); k = (key, s if abs(p[0]) > 1e-6 else 0)
    if k not in half: half[k] = bm.verts.new(p)
    return half[k]
for s in (1, -1):
    g = [[vert((r, c), grid[r][c], s) for c in range(C + 1)] for r in range(NR)]
    for r in range(NR - 1):
        for c in range(C): bm.faces.new((g[r][c], g[r][c + 1], g[r + 1][c + 1], g[r + 1][c]))
    top = [g[r][c] for r, c in ring]
    cols = [top] + [[vert(('b', i, j), bands[i][j], s) for i in range(len(ring))] for j in range(6)]
    for p, q in zip(cols, cols[1:]):
        for i in range(len(ring) - 1): bm.faces.new((p[i], p[i + 1], q[i + 1], q[i]))
    def crease(a, b, v):
        e = bm.edges.get((a, b))
        if e: e[cr] = v
    for i in range(len(ring) - 1):
        end = i < C or i >= len(ring) - 1 - C
        crease(cols[0][i], cols[0][i + 1], .55 if not end else (.30 if i < C else .55))
        crease(cols[5][i], cols[5][i + 1], .5)
    for c in range(4):
        [crease(g[q][c], g[q][c + 1], v) for q, v in B.CREASE]
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
if sum(f.normal.z * f.calc_area() for f in bm.faces) < 0: bmesh.ops.reverse_faces(bm, faces=bm.faces)
me = bpy.data.meshes.new('cage'); bm.to_mesh(me); bm.free()
ob = bpy.data.objects.new('cage', me); bpy.context.collection.objects.link(ob)
md = ob.modifiers.new('s', 'SUBSURF'); md.levels = md.render_levels = 2 if LOD < 2 else 1
ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
V = np.array([v.co[:] for v in ev.vertices]); N = np.array([v.normal[:] for v in ev.vertices])
ev.calc_loop_triangles(); F = np.array([t.vertices[:] for t in ev.loop_triangles])
bpy.data.objects.remove(ob)
F = F[(V[F][:, :, 0].min(1) > -1e-5)]                        # the car's left half (x > 0); mirrored at the end
V[np.abs(V[:, 0]) < 1e-5, 0] = 0
use = np.unique(F); re = -np.ones(len(V), int); re[use] = np.arange(len(use)); V, N, F = V[use], N[use], re[F]
N[V[:, 0] == 0, 0] = 0; N /= np.linalg.norm(N, axis=1)[:, None]
L = np.array(['paint'] * len(F), dtype=object)
BVH = BVHTree.FromPolygons([tuple(v) for v in V], [tuple(f) for f in F])
def hit(o, d):
    p, n, _, _ = BVH.ray_cast(Vector(o), Vector(d).normalized()); return (p, n) if p else (None, None)
side = lambda y, z: hit((2, y, z), (-1, 0, 0))
front = lambda x, z: hit((max(x, 1e-4), -4, z), (0, 1, 0))
rear = lambda x, z: hit((max(x, 1e-4), 4, z), (0, -1, 0))
above = lambda x, y: hit((max(x, 1e-4), y, 3), (0, 0, -1))

# ---------------------------------------------------------------- outlines and cuts
def fillet(P, r, seg=6):
    out = []; P = [Vector(p) for p in P]; n = len(P)
    for i in range(n):
        p, a, b = P[i], P[i - 1], P[(i + 1) % n]; rr = r[i] if isinstance(r, (list, tuple)) else r
        u, v = (a - p), (b - p); q = min(rr, u.length * .45, v.length * .45)
        s, e = p + u.normalized() * q, p + v.normalized() * q
        for t in np.linspace(0, 1, seg): out.append(tuple((1 - t) ** 2 * s + 2 * t * (1 - t) * p + t * t * e))
    return np.array(out)
def sdf(P, Q):
    """distance from each of Q to the closed outline P, less than 0 inside"""
    A_, B_ = P, np.roll(P, -1, 0); d = np.full(len(Q), 1e9); ins = np.zeros(len(Q), bool)
    for a, b in zip(A_, B_):
        e = b - a; L2 = e @ e
        if L2 < 1e-14: continue
        w = Q - a; t = np.clip(w @ e / L2, 0, 1); d = np.minimum(d, np.hypot(*(w - t[:, None] * e).T))
        c = ((a[1] > Q[:, 1]) != (b[1] > Q[:, 1]))
        with np.errstate(divide='ignore', invalid='ignore'): ins ^= c & (Q[:, 0] < (b[0] - a[0]) * (Q[:, 1] - a[1]) / (b[1] - a[1]) + a[0])
    return np.where(ins, -d, d)
def cut(fn, mask):
    """split the triangles where fn is 0 (only edges with both ends in the mask, so neighbours always agree)"""
    global V, N, F, L
    f = fn(V); m = mask(V, N); f = np.where(np.abs(f) < 2e-4, 2e-4, f); new = {}; aV, aN = [], []; keep = np.ones(len(F), bool); nF, nL = [], []
    ok = m[F]; s = f[F] < 0
    cand = np.where((ok.sum(1) >= 2) & (s.any(1)) & (~s.all(1)))[0]
    def mid(a, b):
        k = (a, b) if a < b else (b, a)
        if k not in new:
            a, b = k; t = f[a] / (f[a] - f[b]); new[k] = len(V) + len(aV); aV.append(V[a] + (V[b] - V[a]) * t)
            n = N[a] + (N[b] - N[a]) * t; aN.append(n / np.linalg.norm(n))
        return new[k]
    for i in cand:
        t = list(F[i]); x = [m[t[k]] and m[t[(k + 1) % 3]] and (f[t[k]] < 0) != (f[t[(k + 1) % 3]] < 0) for k in range(3)]
        if not any(x): continue
        keep[i] = False; poly = []; marks = []
        for k in range(3):
            poly.append(t[k])
            if x[k]: marks.append(len(poly)); poly.append(mid(t[k], t[(k + 1) % 3]))
        if len(marks) == 1: q = marks[0]; p = poly[q:] + poly[:q]; out = [p[0:3], [p[0], p[2], p[3]]]
        else:
            a, b = marks; one, two = poly[a:b + 1], poly[b:] + poly[:a + 1]; out = []
            for p in (one, two):
                if len(p) == 3: out.append(p)
                else:
                    P = [V[q] if q < len(V) else aV[q - len(V)] for q in p]
                    out += [[p[0], p[1], p[2]], [p[0], p[2], p[3]]] if np.linalg.norm(P[0] - P[2]) < np.linalg.norm(P[1] - P[3]) else [[p[0], p[1], p[3]], [p[1], p[2], p[3]]]
        nF += out; nL += [L[i]] * len(out)
    if aV: V = np.vstack([V, aV]); N = np.vstack([N, aN]); F = np.vstack([F[keep], np.array(nF)]); L = np.concatenate([L[keep], np.array(nL, dtype=object)])
def refine(fn, mask, near, longer=0.):
    """halves the triangles' edges near an outline (those longer than so much), so its corners come out round"""
    if LOD: return
    global V, N, F, L
    ok = mask(V, N) & (np.abs(fn(V)) < near); new = {}; aV, aN, nF, nL = [], [], [], []; keep = np.ones(len(F), bool)
    def mid(a, b):
        k = (min(a, b), max(a, b))
        if k not in new:
            new[k] = len(V) + len(aV); h = V[k[1]] - V[k[0]]
            bow = ((N[k[0]] @ h) * N[k[0]] - (N[k[1]] @ h) * N[k[1]]) / 8       # keeps the surface's curve
            aV.append((V[k[0]] + V[k[1]]) / 2 + bow); n = N[k[0]] + N[k[1]]; aN.append(n / np.linalg.norm(n))
        return new[k]
    for i in np.where(ok[F].sum(1) >= 2)[0]:
        a, b, c = F[i]; keep[i] = False; x = [ok[p] and ok[q] and (not longer or np.linalg.norm(V[p] - V[q]) > longer) for p, q in ((a, b), (b, c), (c, a))]
        if not any(x): keep[i] = True; continue
        if all(x): p, q, r = mid(a, b), mid(b, c), mid(c, a); out = [(a, p, r), (p, b, q), (r, q, c), (p, q, r)]
        elif sum(x) == 2:
            k = x.index(False); a, b, c = [(a, b, c), (b, c, a), (c, a, b)][k]; p, q = mid(b, c), mid(c, a); out = [(q, p, c), (a, b, p), (a, p, q)]
        else:
            k = x.index(True); a, b, c = [(a, b, c), (b, c, a), (c, a, b)][k]; p = mid(a, b); out = [(a, p, c), (p, b, c)]
        nF += out; nL += [L[i]] * len(out)
    if aV: V = np.vstack([V, aV]); N = np.vstack([N, aN]); F = np.vstack([F[keep], np.array(nF)]); L = np.concatenate([L[keep], np.array(nL, dtype=object)])
def corners(P, prj, mask, sizes=(.08, .04, .02), sharp=40):
    """finer triangles round an outline's sharp corners, where thin lines would break up"""
    P = np.array(P); u, v = P - np.roll(P, 1, 0), np.roll(P, -1, 0) - P
    turn = np.degrees(np.abs(np.arctan2(u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0], (u * v).sum(1)))); P = P[turn > sharp]
    for k in sizes if len(P) else (): refine(lambda q: np.linalg.norm(prj(q)[:, None] - P[None], axis=2).min(1), mask, k, k * .7)
def strip(p, q, w, prj, mask, name, only):
    """a narrow band along a line"""
    p, q = np.array(p), np.array(q); t = (q - p) / np.linalg.norm(q - p); d = lambda P: (prj(P) - p) @ np.array([-t[1], t[0]])
    m = lambda P, n: mask(P, n) & (P[:, 2] > B.BELT)
    cut(lambda P: d(P) - w, m); cut(lambda P: d(P) + w, m); label(lambda P: np.abs(d(P)) - w, m, name, only)
def label(fn, mask, name, only=None):
    c = V[F].mean(1); n = N[F].mean(1); s = (fn(c) < 0) & mask(c, n)
    if only: s &= np.isin(L, only)
    L[s] = name
YZ = lambda P: P[:, [1, 2]]
XZ = lambda P: P[:, [0, 2]]
XY = lambda P: P[:, [0, 1]]
FX = lambda P: np.c_[P[:, 0] + .6 * (P[:, 1] + B.NOSE), P[:, 2]]     # round the front corner
RX = lambda P: np.c_[P[:, 0] - .6 * (P[:, 1] - B.TAIL_Y), P[:, 2]]     # round the rear corner
mS = lambda P, n: (P[:, 0] > .5) & (n[:, 0] > .18)
mF = lambda P, n: (P[:, 1] < B.MF) & (n[:, 2] < (.75 if B.SQUASH == 1 else .95)) & (n[:, 1] < .05)
mR = lambda P, n: (P[:, 1] > B.MR) & (n[:, 2] < .75) & (n[:, 1] > -.05)
mT = lambda P, n: (n[:, 2] > .25) & (P[:, 2] > B.MT)
def area(P, prj, mask, name, off=0., only=None):
    fn = lambda q: sdf(P, prj(q)) - off
    cut(fn, mask); label(fn, mask, name, only)
def gapline(P, prj, mask, w=.0024, only=('paint',)):
    if LOD >= 2: return
    d = lambda q: sdf(P, prj(q)); cut(lambda q: d(q) - w, mask); cut(lambda q: d(q) + w, mask)
    label(lambda q: np.abs(d(q)) - w, mask, 'gap', only)

# wheel arches
for ax in (AXF, AXR):
    fn = lambda q, ax=ax: np.hypot(q[:, 1] - ax, q[:, 2] - ARCH_Z) - ARCH_R
    m = lambda P, n: P[:, 0] > .45
    refine(fn, m, .025)
    if B.CLAD: cl = lambda q: fn(q) - B.CLAD; cut(cl, m); label(cl, m, 'black')
    cut(fn, m); label(fn, m, 'cutaway')
# side glass
if B.DLO: D = fillet(*B.DLO); corners(B.DLO[0], YZ, mS, (.08, .04)); area(D, YZ, mS, 'chrome', .013); area(D, YZ, mS, 'gloss', .004); area(D, YZ, mS, 'glass', -.006)
for a, b, w in B.POSTS: strip(a, b, w, YZ, mS, 'gloss', ['glass'])
# windscreen and rear window
mCab = lambda P, n: (P[:, 1] > .8) & (P[:, 1] < 1.15) & (P[:, 2] > B.BELT) & (n[:, 1] > .3)
SEEN = {'top': (XY, mT), 'rear': (XZ, lambda P, n: mR(P, n) & (P[:, 2] > B.BELT)), 'cab': (XZ, mCab)}
for (prj, m), W in [(SEEN['top'], fillet(*B.SCREEN))] + ([(SEEN[B.BACK[0]], fillet(*B.BACK[1]))] if B.BACK else []):
    if B.FINE: corners(B.BACK[1][0], prj, m, (.12, .06, .03))
    area(W, prj, m, 'gloss', .004); area(W, prj, m, 'glass', -.028)
area(fillet(*B.COWL), XY, mT, 'black', 0, ['paint'])
if B.BED: area(fillet(*B.BED[0]), XY, lambda P, n: mT(P, n) & (P[:, 1] > 1.1), 'bed')
# front: lamps, grille, lower intake
LAMP = fillet(*B.LAMP)
GR = fillet(*B.GRILLE)
for near in (.022, .010):
    for P_, prj_, m_ in ((LAMP, FX, mF), (GR, XZ, mF))[near < .02:]: refine(lambda q: sdf(P_, prj_(q)), m_, near)
if B.SQUASH != 1: refine(lambda q: sdf(LAMP, FX(q)) + .008, mF, .016, .009)
area(LAMP, FX, mF, 'lampgap', .0035); area(LAMP, FX, mF, 'lamp', 0)
area(GR, XZ, mF, 'chrome', .012, ['paint']); area(GR, XZ, mF, 'grille', 0)
LO = fillet(*B.INTAKE)
refine(lambda q: sdf(LO, XZ(q)), mF, .02); area(LO, XZ, mF, 'intake', 0)
VENT = fillet(*B.VENT)
refine(lambda q: sdf(VENT, FX(q)), mF, .02); area(VENT, FX, mF, 'gloss', 0, ['paint'])
area(np.array([(-3, 0), (3, 0), (3, B.SILL), (-3, B.SILL)]), YZ, lambda P, n: P[:, 2] < B.SILL + .108, 'black', 0, ['paint'])
# rear: lamps, plate, lower panel
TAIL = fillet(*B.TAIL)
refine(lambda q: sdf(TAIL, RX(q)), mR, .034); area(TAIL, RX, mR, 'tailgap', .0035); area(TAIL, RX, mR, 'tail', 0)
lp, lm = (RX, lambda P, n: (P[:, 1] > B.MR - .15) & (n[:, 2] < .75)) if B.LOWER_ROUND else (XZ, mR)      # round the corner, or straight on
area(fillet(*B.LOWER), lp, lm, 'black', 0, ['paint'])
PL = fillet(*B.PLATE)
corners(B.PLATE[0], XZ, mR, (.08, .04)); refine(lambda q: sdf(PL, XZ(q)), mR, .02); area(PL, XZ, mR, 'platebay', 0)
# doors, bonnet, boot, bumpers
corners(B.HOOD[0], XY, mT); gapline(fillet(*B.HOOD), XY, mT)
for (P_, r_), seen, (y0, y1, z0, z1), w in B.GAPS:
    prj, m = {'side': (YZ, mS), 'top': (XY, mT), 'rear': (XZ, mR)}[seen]
    here = lambda P, n: m(P, n) & (P[:, 1] > y0) & (P[:, 1] < y1) & (P[:, 2] > z0) & (P[:, 2] < z1)
    if B.FINE: [refine(lambda q: sdf(fillet(P_, r_) if r_ else np.array(P_), prj(q)), here, k, B.FINE) for k in (.12, .07)]
    corners(P_, prj, here); gapline(fillet(P_, r_) if r_ else np.array(P_), prj, here, w)

if B.SCOOP: refine(lambda q: sdf(fillet(*B.SCOOP), YZ(q)), mS, .03); area(fillet(*B.SCOOP), YZ, mS, 'scoop')
if B.OPEN:                                                       # no roof: all above this line goes
    refine(lambda q: sdf(fillet(*B.OPEN), YZ(q)), lambda P, n: P[:, 2] > .85, .04); area(fillet(*B.OPEN), YZ, lambda P, n: P[:, 2] > .85, 'open')

# ---------------------------------------------------------------- the shell into parts
def send(V_, N_, F_, m):
    u, i = np.unique(F_, return_inverse=True); i = i.reshape(F_.shape); a, n = V_[u], N_[u]
    add(m, a, n, i.tolist()); add(m, a * [-1, 1, 1], n * [-1, 1, 1], i[:, ::-1].tolist())
def recess(name, depth, wall, floor=None, lens=None):
    """sinks an area straight in, with walls round it; floor: material, or a function giving one for each face"""
    fs = F[L == name]
    if not len(fs): print('EMPTY', name); return
    if lens: send(V, N, fs, lens)
    d = N * depth if np.isscalar(depth) else depth(V, N); Vi = V - d
    if callable(floor): kinds = floor(V[fs].mean(1)); [send(Vi, N, fs[kinds == k], k) for k in set(kinds)]
    elif floor: send(Vi, N, fs, floor)
    E = {}
    for a, b, c in fs:
        for e in ((a, b), (b, c), (c, a)): E[e] = 1
    W, WN, WF = [], [], []
    for a, b in E:
        if (b, a) in E or (V[a][0] < 1e-6 and V[b][0] < 1e-6): continue
        h = (V[a] + V[b]) / 2
        if name == 'cutaway' and min(math.hypot(h[1] - ax - .0, h[2] - ARCH_Z) for ax in (AXF, AXR)) < ARCH_R - .006: continue   # the shell's own lower edge
        n = np.cross(N[a] + N[b], V[b] - V[a]); l = np.linalg.norm(n)
        if l < 1e-12: continue
        o = len(W); W += [V[a], V[b], Vi[b], Vi[a]]; WN += [n / l] * 4; q = [o, o + 1, o + 2, o + 3]
        fn = np.cross(V[b] - V[a], Vi[b] - V[a]); WF.append(q if fn @ n > 0 else q[::-1])
    W, WN = np.array(W), np.array(WN)
    add(wall, W, WN, WF); add(wall, W * [-1, 1, 1], WN * [-1, 1, 1], [f[::-1] for f in WF])
for k in ('paint', 'chrome', 'gloss', 'black', 'glass'): send(V, N, F[L == k], k)
for k in ('gap', 'lampgap', 'tailgap'): send(V, N, F[L == k], 'gap')      # 5 mm wide: black is enough, and saves 13,000 triangles
recess('cutaway', lambda V, N: np.tile([.035, 0, 0], (len(V), 1)), 'black' if B.CLAD or B.SQUASH != 1 else 'paint')
back = lambda d: (lambda V, N: np.tile([0, -d, 0], (len(V), 1)))
recess('grille', back(.045), 'gloss', 'gap'); recess('intake', back(.05), 'black', 'gap')
recess('platebay', back(-.018), 'paint', 'paint')
def lampfloor(q):
    d = sdf(LAMP, FX(q)); return np.where((d > -.0125) & (FX(q)[:, 1] > B.DRL), 'led', 'housing').astype(object)
def tailfloor(q):
    d = sdf(TAIL, RX(q)); return np.where((d > -.022) & (d < -.006), 'redled', 'housing').astype(object)
for P, prj, m, name, offs in ((LAMP, FX, mF, 'lamp', (-.0125,)), (TAIL, RX, mR, 'tail', (-.006, -.022))):
    for o in offs: cut(lambda q: sdf(P, prj(q)) - o, m)
recess('lamp', lambda V, N: np.where(sdf(LAMP, FX(V))[:, None] > -.013, N * .010, N * .045), 'housing', lampfloor, 'lens')
recess('tail', lambda V, N: np.where(sdf(TAIL, RX(V))[:, None] > -.0225, N * .012, N * .030), 'housing', tailfloor, 'redlens')
if B.SCOOP: recess('scoop', lambda V, N: N * .05 + [0, -.05, 0], 'black', 'black')
if B.OPEN: recess('open', .020, 'trim')
if B.BED: recess('bed', lambda V, N: np.tile([0, 0, B.BED[1]], (len(V), 1)), 'black', 'black')
# the shell's inside, seen through the glass: headlining and pillars
fs = F[np.isin(L, ['paint', 'gloss', 'chrome', 'black']) & (V[F][:, :, 2].min(1) > B.TRIM[0]) & (V[F][:, :, 1].min(1) > B.TRIM[1]) & (V[F][:, :, 1].max(1) < B.TRIM[2])]
u, i = np.unique(fs, return_inverse=True); i = i.reshape(fs.shape); a, n = V[u] - N[u] * .018, -N[u]
add('trim', a, n, i[:, ::-1].tolist()); add('trim', a * [-1, 1, 1], n * [-1, 1, 1], i.tolist())

# ---------------------------------------------------------------- lamps, grille, badge, plates
for fx, z in B.LEDS:
    x = fx + .02
    for _ in range(12):
        p, n = front(x, z)
        if not p: x -= .02; continue
        x += (fx - (p.x + .6 * (p.y + B.NOSE))) * .6
    p, n = front(x, z)
    if not p: continue
    M = Matrix.Translation(p + Vector((0, .024, 0))) @ Matrix.Rotation(-math.pi / 2, 4, 'Z')
    lathe('chrome', [(.0215, -.02), (.0225, .008), (.0195, .008), (.0165, -.004)], M, 20, mirror=True)
    lathe('led', [(.0165, -.004), (.012, .002), (.006, .0045), (0, .005)], M, 20, mirror=True)
def across(z, w, off, fn, n=17):
    pts = []
    for x in np.linspace(-w, w, n):
        p, _ = fn(abs(x), z)
        if p: pts.append((x, p.y + off, z))
    return pts
def width(P, z):
    xs = [a[0] + (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]) for a, b in zip(P, np.roll(P, -1, 0)) if (a[1] > z) != (b[1] > z)]; return max(xs)
for z in np.linspace(*B.SLATS[:3]): tube('gloss', across(z, width(GR, z) - .002, .018, front), B.SLATS[3], 6, flat=.6)
for x in np.linspace(-B.BARS[0], B.BARS[0], B.BARS[1]):
    p = [(x, front(abs(x), z)[0].y + .026, z) for z in np.linspace(*B.BARS[2:], 7) if width(GR, z) > abs(x)]
    if len(p) > 2: tube('black', p, .0035, 5)
for z in B.LOW_SLATS: tube('black', across(z, width(LO, z) - .002, .022, front), .006, 6)
if B.LOW_CHROME: tube('chrome', across(*B.LOW_CHROME, -.004, front), .005, 6)
def badge(p, s, r, lean=0.):
    M = Matrix.Translation(p) @ Matrix.Rotation(s * math.pi / 2, 4, 'Z') @ Matrix.Rotation(-lean, 4, 'Y')
    lathe('chrome', [(r, -.012), (r, .004), (r * .93, .007), (r * .86, .005)], M, 32)
    ring_ = [Vector((.0052, r * .87 * math.cos(a), r * .87 * math.sin(a))) for a in np.linspace(0, 2 * math.pi, 40, endpoint=False)]
    P = [Vector((.0068, 0, 0))] + ring_; R = M.to_3x3(); f = [(0, 1 + k, 1 + (k + 1) % 40) for k in range(40)]
    add('badge', [(M @ p)[:] for p in P], [(R @ Vector((1, p.y * 1.2 / r * .1, p.z * 1.2 / r * .1))).normalized()[:] for p in P], f)
    BADGE_UV.extend((.5 + p.y / r / .87 / 2, .5 + p.z / r / .87 / 2) for p in P)
p, n = front(0, B.BADGES[0]); on = sdf(GR, np.array([[0, B.BADGES[0]]]))[0] > 0      # on the paint, not the grille: lies along it
badge(p + Vector((0, 0 if on else .004, 0)), -1, B.BADGES[1], math.atan2(n.z, -n.y) if on else 0)
badge(rear(0, B.BADGES[2])[0] + Vector((0, .002, 0)), 1, B.BADGES[3])
def letters(txt, z0, size, spacing):
    """raised chrome letters that follow the boot lid"""
    cu = bpy.data.curves.new('t', 'FONT'); cu.body = txt; cu.size = size * 1.4; cu.align_x = 'CENTER'; cu.align_y = 'CENTER'; cu.resolution_u = 2; cu.space_character = spacing; cu.offset = size * .018; cu.extrude = .0028
    o = bpy.data.objects.new('t', cu); bpy.context.collection.objects.link(o); m2 = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    bm = bmesh.new(); bm.from_mesh(m2); bpy.data.objects.remove(o); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    for v in bm.verts:                                         # seen from behind, right is -x
        x, z, up = -v.co.x, z0 + v.co.y, v.co.z; p = rear(abs(x), z)[0]; v.co = (x, p.y + .0024 + up, z)
    add_bm('chrome', bm, None, 30)
if LOD < 2: letters('BIG SPLASH', *B.LETTERS)
def plate(y, z, s, tilt):
    M = Matrix.Translation((0, y, z)) @ Matrix.Rotation(tilt, 4, 'X') @ (Matrix.Rotation(math.pi, 4, 'Z') if s > 0 else Matrix())
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1); bmesh.ops.scale(bm, vec=(.305, .004, .152), verts=bm.verts); add_bm('plate', bm, M)
    for txt, size, dz in (('SPL 4SH', .057, -.012), ('FAIRWAY STATE', .019, .052)):
        cu = bpy.data.curves.new('t', 'FONT'); cu.body = txt; cu.size = size * 1.35; cu.align_x = 'CENTER'; cu.align_y = 'CENTER'; cu.resolution_u = 2; cu.offset = size * .012
        o = bpy.data.objects.new('t', cu); bpy.context.collection.objects.link(o); m2 = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        bm = bmesh.new(); bm.from_mesh(m2); bpy.data.objects.remove(o)
        T = M @ Matrix.Translation((0, -.0026, dz)) @ Matrix.Rotation(math.pi / 2, 4, 'X'); bm.transform(T); bm.normal_update(); n = (T.to_3x3() @ Vector((0, 0, 1))).normalized()
        add('ink', [v.co[:] for v in bm.verts], [n[:]] * len(bm.verts), [[v.index for v in (f.verts if f.normal.dot(n) > 0 else f.verts[::-1])] for f in bm.faces]); bm.free()
pr, nr = rear(0, B.PLATE_Z); plate(pr.y - .010, B.PLATE_Z, 1, math.atan2(nr.z, nr.y) * 1.)
if B.PLATE_BAR: tube('chrome', [(x, y + .006, z) for x, y, z in across(B.PLATE_BAR, .27, 0, rear)], .006, 6)
for x, z0, z in B.PIPES:                                               # tailpipes
    M = Matrix.Translation((x, rear(x, z0)[0].y - .035, z)) @ Matrix.Rotation(math.pi / 2, 4, 'Z') @ Matrix.Diagonal((1, 1.5, .85, 1))
    lathe('chrome', [(.036, -.03), (.040, .045), (.037, .048), (.034, .04), (.033, -.02)], M, 28, mirror=True); lathe('gap', [(.033, -.01), (0, -.012)], M, 28, mirror=True)
for z, fn, m, off, x0, x1 in (((B.REFLECTOR, rear, 'redlens', .002, .62, .76),) if B.REFLECTOR else ()):
    P = [fn(x, z)[0] for x in np.linspace(x0, x1, 6)]; tube(m, [(p.x, p.y + off, z) for p in P if p], .009, 6, True, .9)

# ---------------------------------------------------------------- handles, mirrors, wipers, aerial
for y, hz in B.HANDLES:
    pts = []
    for t in np.linspace(-1, 1, 11):
        p, n = side(y + .098 * t, hz + .004 * t); pts.append(p + n * (.004 + .017 * (1 - t ** 4)))
    tube('paint', pts, .0105, 8, True, 1.05)
    p, n = side(y, hz)
    bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=14, v_segments=6, radius=1)
    add_bm('gap', bm, Matrix.Translation(p - n * .001) @ n.to_track_quat('X', 'Z').to_matrix().to_4x4() @ Matrix.Diagonal((.0025, .062, .021, 1)), 60, True)
def pod(m, loc, size, rot, clip=None, e=.72, mirror=True, seg=(18, 10)):
    bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=seg[0], v_segments=seg[1], radius=1)
    sg = lambda v, p: math.copysign(abs(v) ** p, v)
    for v in bm.verts:
        c = v.co; c.x, c.y, c.z = sg(c.x, e), sg(c.y, .9), sg(c.z, e)
        if c.y < 0: c.x *= 1 - .18 * c.y ** 2; c.z *= 1 - .25 * c.y ** 2
    if clip is not None: bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, clip, 0), plane_no=(0, 1, 0), clear_outer=True); bmesh.ops.holes_fill(bm, edges=[e_ for e_ in bm.edges if e_.is_boundary])
    add_bm(m, bm, Matrix.Translation(loc) @ Euler(rot).to_matrix().to_4x4() @ Matrix.Diagonal((*size, 1)), 45, mirror)
ML, MR_ = Vector(B.MIRROR), (0, .06, -.10); MT_ = B.MIRROR_TALL
pod('paint', ML, (.112, .092, .068 * MT_), MR_, .35, seg=(22, 12))
pod('gloss', ML + Vector((.002, .010, -.004)), (.108, .086, .064 * MT_), MR_, .42)
pod('mirror', ML + Vector((.003, .045, .000)), (.096, .006, .054 * MT_), MR_, e=.6)
tube('gloss', [ML + Vector(q) for q in ((-.215, .025, -.040), (-.145, .019, -.040), (-.055, .007, -.028))], .026, 10, True, .55)
p = above(0, B.AERIAL)[0]
bm = bmesh.new()                                                 # the aerial's fin
rings = [[bm.verts.new((w * k, y0 + (y1 - y0) * t, z)) for t, k in ((0, 0), (.35, 1), (.75, .8), (1, .15), (1, -.15), (.75, -.8), (.35, -1))] for w, y0, y1, z in ((.030, -.085, .080, -.012), (.022, -.050, .078, .018), (.010, .005, .076, .042), (.003, .040, .072, .055))]
for a, b in zip(rings, rings[1:]):
    for k in range(7): bm.faces.new((a[k], a[(k + 1) % 7], b[(k + 1) % 7], b[k]))
bm.faces.new(rings[-1]); add_bm('paint', bm, Matrix.Translation(p), 50)
def on_glass(x, y, h): p, n = above(abs(x), y); n = Vector((math.copysign(n.x, x) if x else 0, n.y, n.z)); return Vector((x, p.y, p.z)) + n * h
for xs, ys, xe, ye in ((.50, -.835, -.06, -.840), (-.08, -.925, -.60, -.700)):
    ys += B.WIPERS; ye += B.WIPERS
    blade = [on_glass(xs + (xe - xs) * t, ys + (ye - ys) * t + (.045 if xs > 0 else -.0) * math.sin(math.pi * t) - .055 * math.sin(math.pi * t), .010) for t in np.linspace(0, 1, 9)]
    tube('black', blade, .0055, 5); tube('black', [on_glass(xs, ys - .03, .012), blade[2] + Vector((0, -.012, .012)), blade[4] + Vector((0, 0, .010))], .007, 6)

if B.RAILS:                                                      # roof rails
    x, y0, y1 = B.RAILS; P = [above(x, y)[0] for y in np.linspace(y0, y1, 15)]
    rail = [p + Vector((0, 0, .034 * min(1, i / 1.4, (14 - i) / 1.4))) for i, p in enumerate(P)]
    tube('chrome', rail, .0125, 8, True, 1.1); tube('black', [P[7] + Vector((0, 0, -.01)), rail[7]], .012, 6, True)
if B.HOOPS:                                                      # behind the two seats
    x, y, w, h = B.HOOPS; z = above(x, y)[0].z - .01
    tube('chrome', [(x + w * math.copysign(abs(math.cos(a)) ** .6, math.cos(a)), y - .05 * math.sin(a), z + h * math.sin(a) ** .7) for a in np.linspace(0, math.pi, 19)], .017, 10, True)
if B.LOUVRES:                                                    # slats over the engine
    y0, y1, n, w = B.LOUVRES
    for y in np.linspace(y0, y1, n): tube('gloss', [Vector((x, *(above(abs(x), y)[0] + Vector((0, 0, .008)))[1:])) for x in np.linspace(-w, w, 9)], .030, 6, flat=.3)
if B.STEP:                                                       # side steps
    x, z, y0, y1 = B.STEP; tube('black', [(x - .16, y0 - .06, z + .03), (x - .03, y0, z), (x, y0 + .08, z), (x, (y0 + y1) / 2, z), (x, y1 - .08, z), (x - .03, y1, z), (x - .16, y1 + .06, z + .03)], .042, 10, True, .75)
if B.BED:
    z = ROWS[-3][1] - B.BED[1]
    for x in np.linspace(-.66, .66, 9): rbox('trim' if LOD < 2 else 'black', (.05, 1.36, .012), (x, 1.855, z + .006), r=0)
    rbox('black', (.27, 1.02, .29), (.665, AXR, z + .145), r=.05, mirror=True)      # over the wheels

# ---------------------------------------------------------------- wheels
def wheel(ax):
    k_ = WR / .338; M = Matrix.Translation((OUT - .1125 * k_, ax, WR)) @ Matrix.Scale(k_, 4)
    s = [(.236, -.090), (.246, -.104), (.262, -.110), (.292, -.1125), (.315, -.107), (.328, -.096), (.3355, -.080)]
    tread = []
    for g in (-.052, -.018, .018, .052): tread += [(.338, g - .005), (.331, g - .0042), (.331, g + .0042), (.338, g + .005)]
    prof = s + tread + [(r, -x) for r, x in s[::-1]]
    prof = [p for q in prof for p in ([q] if q != (.292, .1125) else [(.300, .1115), (.297, .1137), (.289, .1140), (.286, .1125)])]
    PIECE[0] = 'Wheel' if ax < 0 else 'spare'
    lathe('tyre', prof, M, 40, 32, True)
    lathe('rim', [(.236, -.094), (.243, -.102), (.236, -.104), (.222, -.092), (.214, -.05), (.212, .055), (.224, .082), (.231, .096), (.238, .103), (.2435, .1035), (.2435, .098)], M, 48, 40, True)
    lathe('steel', [(.060, .012), (.162, .012), (.165, .010), (.165, -.012), (.162, -.014), (.060, -.014)], M, 32, 30, True)
    lathe('rimdark', [(.085, .012), (.085, .036), (.070, .042), (0, .042)], M, 32, 30, True)
    lathe('gap', [(.212, -.045), (0, -.045)], M, 48, 30, True)
    PIECE[0] = 'HubF' if ax < 0 else 'HubR'
    bm = bmesh.new()                                             # the caliper, ahead of the front disc and behind the rear one
    a0 = math.pi if ax > 0 else 0.
    pr_ = [(.105, -.03), (.178, -.03), (.186, -.018), (.186, .026), (.176, .036), (.108, .036)]
    R = [[bm.verts.new((x, r * math.cos(a), r * math.sin(a))) for r, x in pr_] for a in np.linspace(a0 - .42, a0 + .42, 9)]
    for p, q in zip(R, R[1:]):
        for i in range(6): bm.faces.new((p[i], p[(i + 1) % 6], q[(i + 1) % 6], q[i]))
    bm.faces.new(R[0]); bm.faces.new(R[-1]); add_bm('caliper', bm, M, 35, True); PIECE[0] = 'Wheel' if ax < 0 else 'spare'
    count, halves, apart, wide = B.SPOKES
    for k in range(count):
        for sgn in halves:
            base = 2 * math.pi * k / count + math.pi / 2; st = []
            for r, off, w, x, dp in ((.030, .012, .020, .078, .034), (.062, .021, .0150, .080, .032), (.110, .030, .0125, .081, .028), (.165, .042, .0120, .086, .024), (.205, .053, .0130, .092, .022), (.232, .061, .0165, .095, .020)):
                rad = Vector((0, math.cos(base), math.sin(base))); tan = Vector((0, -math.sin(base), math.cos(base))); w *= wide; c0 = rad * r + tan * off * apart * sgn; ex = Vector((1, 0, 0))
                st.append([c0 + tan * w * .72 + ex * x, c0 + tan * w + ex * (x - .005), c0 + tan * w * .8 + ex * (x - dp), c0 - tan * w * .8 + ex * (x - dp), c0 - tan * w + ex * (x - .005), c0 - tan * w * .72 + ex * x])
            face, body = bmesh.new(), bmesh.new()
            for b_, ids in ((face, (4, 5, 0, 1)), (body, (1, 2, 3, 4))):
                R = [[b_.verts.new(q[i]) for i in ids] for q in st]
                for p, q in zip(R, R[1:]):
                    for i in range(3): b_.faces.new((p[i], p[i + 1], q[i + 1], q[i]))
            for b_, m in ((face, 'rim'), (body, 'rimdark')):
                # open strips: turn them outward by hand
                bmesh.ops.recalc_face_normals(b_, faces=b_.faces); b_.normal_update()
                tot = sum(((f.normal.x if m == 'rim' else -f.normal.x) * f.calc_area() for f in b_.faces))
                if tot < 0: bmesh.ops.reverse_faces(b_, faces=b_.faces)
                b_.transform(M); b_.normal_update(); VV, NN, FF = [], [], []
                for f in b_.faces:
                    o = len(VV)
                    for v in f.verts:
                        n = sum((g.normal for g in v.link_faces if g.normal.dot(f.normal) > .85), Vector()).normalized(); VV.append(v.co[:]); NN.append(n[:])
                    FF.append(list(range(o, o + 4)))
                add(m, VV, NN, FF); add(m, [(-a, b, c) for a, b, c in VV], [(-a, b, c) for a, b, c in NN], [f[::-1] for f in FF]); b_.free()
        a = 2 * math.pi * (k + .5) / count + math.pi / 2
        lathe('steel', [(.0085, .06), (.0085, .083), (.006, .086), (0, .086)], M @ Matrix.Translation((0, .052 * math.cos(a), .052 * math.sin(a))), 6, 20, True)
    lathe('rim', [(.068, .055), (.066, .077), (.034, .081)], M, 40, 40, True)
    lathe('gloss', [(.034, .081), (.031, .085), (0, .086)], M, 32, 30, True)
    PIECE[0] = 'Body'
    # the arch's lining: open toward the wheel
    a0 = math.asin((B.LINING - ARCH_Z) / (ARCH_R + .004)); A_ = np.linspace(a0, math.pi - a0, 26); R = ARCH_R + .004; VV, NN, FF = [], [], []
    for a in A_:
        c_, s_ = math.cos(a), math.sin(a)
        VV += [(.93, ax + R * c_, ARCH_Z + R * s_), (.56, ax + R * c_, ARCH_Z + R * s_)]; NN += [(0, -c_, -s_)] * 2
    # trimmed to just inside the body's own edge
    for i in range(0, len(VV), 2):
        x, y, z = VV[i]; e = side(ax + (y - ax) * 1.02, max(.2, ARCH_Z + (z - ARCH_Z) * 1.02))[0]; VV[i] = ((e.x if e else .88) - .030, y, z)
    for i in range(len(A_) - 1): FF.append([2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2])
    o = len(VV); VV.append((.56, ax, ARCH_Z)); NN.append((1, 0, 0))
    for a in A_: VV.append((.56, ax + R * math.cos(a), ARCH_Z + R * math.sin(a))); NN.append((1, 0, 0))
    for i in range(len(A_) - 1): FF.append([o, o + 1 + i, o + 2 + i])
    add('black', VV, NN, FF); add('black', [(-a, b, c) for a, b, c in VV], [(-a, b, c) for a, b, c in NN], [f[::-1] for f in FF])
wheel(AXF); wheel(AXR)
mid = (AXF + AXR) / 2
rbox('black', (1.10, B.FLOOR[0], .05), (0, B.FLOOR[1], B.FLOOR[2]), r=0); rbox('black', (1.70, AXR - AXF - 2 * ARCH_R - .076, .05), (0, mid, B.FLOOR[2] - .005), r=0)

# ---------------------------------------------------------------- the cabin
SHIFT[1:] = [*B.CABIN, B.SQUASH]
rbox('trim', (1.46, 2.3, .04), (0, .42, .30), r=0)
rbox('trim', (.05, B.DOOR_CARD[0], .64), (.770, B.DOOR_CARD[1], .620), r=.02, mirror=True)
rbox('trim', (1.36, .40, .28), (0, -.60, .790), (-.10, 0, 0), r=.06, seg=3)
rbox('gloss', (.44, .02, .14), (.0, -.415, .985), (-.15, 0, 0), r=.008)
rbox('trim', (.34, .16, .07), (.37, -.47, .965), r=.03)
rbox('trim', (.24, 1.15, .30), (0, .10, .45), r=.04)
rbox('trim', (1.02, .30, .02), (0, -.80, .890), r=0)
if B.SHELF and B.REAR_SEAT is not None and not B.BED: rbox('trim', (1.36, .52, .03), (0, 1.62, .975), r=.01)
if B.REAR_SEAT is not None and not B.BED: rbox('trim', (1.40, .05, .70), (0, 1.42, .65), (-.30, 0, 0), r=.01)
for x in (.375,):
    rbox('cloth', (.50, .52, .16), (x, .12, .50), (.10, 0, 0), .06, 2, True)
    rbox('cloth', (.49, .14, .62), (x, .45, .83), (-.28, 0, 0), .06, 3, True, (.82, .8))
    rbox('cloth', (.24, .09, .16), (x, .575, 1.205), (-.20, 0, 0), .04, 3, True)
    for back in [] if B.REAR_SEAT is None else [B.REAR_SEAT] + ([B.REAR_SEAT + B.THIRD] if B.THIRD else []):
        SHIFT[1] += back
        rbox('cloth', (.60, .50, .16), (x * .93, 1.02, .52), (.10, 0, 0), .06, 2, True)
        rbox('cloth', (.62, .14, .56), (x * .93, 1.33, .80), (-.36, 0, 0), .06, 3, True, (.92, .8))
        rbox('cloth', (.22, .08, .11), (x, 1.475, 1.105), (-.25, 0, 0), .035, 3, True)
        SHIFT[1] -= back
M = Matrix.Translation((.37, -.300, .915)) @ Matrix.Rotation(math.radians(-24), 4, 'X') @ Matrix.Rotation(math.pi / 2, 4, 'Z')
lathe('trim', [(.182 + .014 * math.cos(a), .014 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 9)], M, 32, 80)
lathe('trim', [(.062, -.05), (.060, .0), (.03, .012), (0, .013)], M, 20)
for a in (0, math.pi, -math.pi / 2): rbox('trim', (.018, .13, .034), M @ Matrix.Rotation(a, 4, 'X') @ Vector((0, .12, 0)), (M @ Matrix.Rotation(a, 4, 'X')).to_euler(), .006)
if not B.HANG: rbox('gloss', (.23, .025, .062), (0, -.150, 1.262), r=.012)
SHIFT[1:] = 0., 0., 1.
if B.HANG and not B.BULKHEAD:
    y = ROWS[8][0] - .11; rbox('gloss', (.23, .025, .058), (0, y + .02, above(0, y)[0].z - .062), r=.012)
if B.BACKWALL:                                                   # behind the seats: a wall, and a shelf as far as the glass goes
    top = B.OPEN[0][0][1] - .012 if B.OPEN else B.BULKHEAD or B.BELT - .02
    low = B.FLOOR[2] if B.BULKHEAD else .20; rbox('trim', (1.42, .03, top - low), (0, B.BACKWALL, (top + low) / 2), r=0)
    if not B.OPEN and not B.BULKHEAD:
        rbox('trim', (1.24, 1.72 - B.BACKWALL, .02), (0, (B.BACKWALL + 1.72) / 2, top - .03), r=0)
        z = above(.52, 1.71)[0].z - .035; rbox('trim', (1.04, .02, z - top + .04), (0, 1.71, (z + top - .04) / 2), r=0)

# ---------------------------------------------------------------- objects
group = bpy.data.collections.new('Car'); bpy.context.scene.collection.children.link(group); obs = []; lo = np.full(3, 9.); hi = -lo; tris = 0
for k, (v, n, f) in PARTS.items():
    if not f: continue
    me = bpy.data.meshes.new(k); me.from_pydata(v, [], f); me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); me.normals_split_custom_set_from_vertices(n)
    if k == 'badge':
        uv = me.uv_layers.new(name='UVMap')
        for l in me.loops: uv.data[l.index].uv = BADGE_UV[l.vertex_index]
    me.materials.append(MATS[k]); o = bpy.data.objects.new(k, me); group.objects.link(o); obs.append(o)
    a = np.array(v); lo = np.minimum(lo, a.min(0)); hi = np.maximum(hi, a.max(0)); t = sum(len(q) - 2 for q in f); tris += t; print('  ', k, t)
print('CAR', tris, 'triangles, from', lo.round(3), 'to', hi.round(3))

if DRIVE:
    # left wheel only (the right one is it turned half round), hubs one a corner; each about its own axle's middle
    HX = B.HX or OUT - .1125 * WR / .338; HUBS = {'FL': (HX, AXF, WR), 'FR': (-HX, AXF, WR), 'RL': (HX, AXR, WR), 'RR': (-HX, AXR, WR)}
    def piece(name, parts, side_, at):
        out = []
        for k, (v, n, f) in parts.items():
            f = [q for q in f if v[q[0]][0] * side_ > 0]
            if not f: continue
            u = sorted({i for q in f for i in q}); ix = {a: b for b, a in enumerate(u)}
            me = bpy.data.meshes.new(k); me.from_pydata([[a - b for a, b in zip(v[i], at)] for i in u], [], [[ix[i] for i in q] for q in f])
            me.polygons.foreach_set('use_smooth', [True] * len(f)); me.normals_split_custom_set_from_vertices([n[i] for i in u]); me.materials.append(MATS[k])
            o = bpy.data.objects.new(k, me); group.objects.link(o); out.append(o)
        return out
    DRV = {'Body': obs, 'Wheel': piece('Wheel', PIECES['Wheel'], 1, HUBS['FL'])}
    for c in HUBS: DRV['Hub' + c] = piece(c, PIECES.get('Hub' + c[0], {}), 1 if c[1] == 'L' else -1, HUBS[c])
def paint(name):
    c = COLORS[name]; b = next(n for n in MATS['paint'].node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*c[0], 1); b.inputs['Metallic'].default_value = c[1]; b.inputs['Roughness'].default_value = c[2]
if opt('--mod'):
    d = os.path.join(opt('--mod'), 'objects'); os.makedirs(d, exist_ok=True)
    for name in COLORS:
        paint(name); bpy.ops.object.select_all(action='DESELECT'); [o.select_set(True) for o in obs]
        p = os.path.join(d, f'{BODY}_{name}.glb')
        bpy.ops.export_scene.gltf(filepath=p, export_format='GLB', use_selection=True, export_yup=True, export_animations=False, export_texcoords=True)
        print('MADE', p, os.path.getsize(p) // 1024, 'KB')
    paint(SHOW)

# ---------------------------------------------------------------- the game's own copy
if opt('--game'):
    # One mesh, one body material (unreal/make_cars.py): colour in the vertices, (roughness, metal) in UV 1, (what it is,
    # glow) in UV 2 - what it is: 0 as coloured, 1 the paint, 2 the wheels. V is stored upside down: the import turns it.
    KIND = {'paint': 1, 'rim': 2}; GLOW = {'led': .5, 'redled': .45}; GLASSY = ('glass', 'lens', 'redlens')
    SLOT = [bpy.data.materials.new(n) for n in ('M_BS_Car', 'M_BS_Glass', 'M_BS_Badge')]
    def send_out(obs, title, tris):
        TOTAL = {1: 26000, 2: 8000, 3: 2500, 4: 520}.get(LOD); full = sum(len(o.data.polygons) for o in obs)
        WHOLE = {o.name.split('.')[0]: o.data.copy() for o in obs}
        for o in obs:
            k = o.name.split('.')[0]; me = o.data; b = next(n for n in MATS[k].node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
            if TOTAL:
                bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.triangulate(bm, faces=bm.faces); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.0005); bm.to_mesh(me); bm.free()
                m = o.modifiers.new('d', 'DECIMATE'); m.ratio = min(1, TOTAL / tris); m.use_collapse_triangulate = True
                me2 = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); o.modifiers.clear(); o.data = me2
                if me2.has_custom_normals: me2.attributes.remove(me2.attributes['custom_normal'])
                me2.shade_smooth(); me = me2
                if LOD < 4:                                                        # the whole car's shading on the simpler shape
                    src = bpy.data.objects.new('src', WHOLE[k]); group.objects.link(src); m = o.modifiers.new('n', 'DATA_TRANSFER'); m.object = src
                    m.use_loop_data = True; m.data_types_loops = {'CUSTOM_NORMAL'}; m.loop_mapping = 'POLYINTERP_NEAREST'
                    o.data = me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); o.modifiers.clear(); bpy.data.objects.remove(src)
            rgb = [1., .02, .015] if k == 'redled' else [.012, .07, .024] if k == 'badge' else list(b.inputs['Base Color'].default_value)[:3]
            a = b.inputs['Alpha'].default_value; rough, metal = b.inputs['Roughness'].default_value, b.inputs['Metallic'].default_value
            col = me.color_attributes.new('Col', 'FLOAT_COLOR', 'CORNER'); n = len(me.loops)
            col.data.foreach_set('color', np.tile([c ** (1 / 2.2) for c in rgb] + [a], n).astype(np.float32))
            if 'UVMap' not in me.uv_layers: me.uv_layers.new(name='UVMap').data.foreach_set('uv', np.zeros(n * 2, np.float32))
            for name, uv in (('RM', (rough, 1 - metal)), ('Kind', (KIND.get(k, 0), 1 - GLOW.get(k, 0)))): me.uv_layers.new(name=name).data.foreach_set('uv', np.tile(uv, n).astype(np.float32))
            me.materials.clear(); [me.materials.append(m) for m in SLOT]
            me.polygons.foreach_set('material_index', [1 if k in GLASSY and LOD < 2 else 2 if k == 'badge' and LOD < 2 else 0] * len(me.polygons))
        bpy.ops.object.select_all(action='DESELECT'); [o.select_set(True) for o in obs]; bpy.context.view_layer.objects.active = obs[0]; bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active; o.name = o.data.name = title; bpy.ops.object.material_slot_remove_unused()
        os.makedirs(opt('--game'), exist_ok=True)
        bpy.ops.export_scene.fbx(filepath=os.path.join(opt('--game'), title + '.fbx'), use_selection=True, object_types={'MESH'}, mesh_smooth_type='OFF', use_triangles=True, colors_type='LINEAR', add_leaf_bones=False, bake_anim=False)
        print('GAME', title, sum(len(q.vertices) - 2 for q in o.data.polygons), 'triangles', [u.name for u in o.data.uv_layers], [m.name for m in o.data.materials])
    if DRIVE:
        total = sum(len(p.vertices) - 2 for q in DRV.values() for o in q for p in o.data.polygons)
        for k, q in DRV.items():
            if q: send_out(q, f'{B.NAME}{k}_{LOD}', total)
    else: send_out(obs, f'{B.NAME}_{LOD}', tris)
    sys.exit(0)

if DRIVE and not opt('--game'):
    # put together to look at: turn Steer_FL and _FR about Z, the Roll_ ones about X
    for c, at in HUBS.items():
        st = bpy.data.objects.new('Steer_' + c, None); ro = bpy.data.objects.new('Roll_' + c, None)
        for e in (st, ro): e.empty_display_size = .2; group.objects.link(e)
        st.location = at; ro.parent = st; right = c[1] == 'R'
        for o in DRV['Hub' + c]: o.parent = st
        for o in DRV['Wheel']:
            q = o if c == 'FL' else o.copy()
            if c != 'FL': group.objects.link(q)
            q.parent = ro; q.rotation_euler = (0, 0, math.pi if right else 0)
        st.rotation_euler.z = math.radians(float(opt('--steer', 0))) if c[0] == 'F' else 0
        ro.rotation_euler.x = math.radians(float(opt('--roll', 0)))

# ---------------------------------------------------------------- pictures
sc = bpy.context.scene; w = bpy.data.worlds.new('sky'); sc.world = w; w.use_nodes = True; nt = w.node_tree
bg = next(n for n in nt.nodes if n.type == 'BACKGROUND'); sky = nt.nodes.new('ShaderNodeTexSky'); sky.sun_elevation = math.radians(38); sky.sun_rotation = math.radians(215); sky.sun_intensity = .5
nt.links.new(sky.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .22
gm = bpy.data.materials.new('asphalt'); gm.use_nodes = True; nt = gm.node_tree; b = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
ns = nt.nodes.new('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 260; rp = nt.nodes.new('ShaderNodeValToRGB'); rp.color_ramp.elements[0].color = (.045, .045, .047, 1); rp.color_ramp.elements[1].color = (.15, .15, .15, 1)
tc = nt.nodes.new('ShaderNodeTexCoord'); nt.links.new(tc.outputs['Object'], ns.inputs['Vector']); nt.links.new(ns.outputs[0], rp.inputs[0]); nt.links.new(rp.outputs[0], b.inputs['Base Color']); b.inputs['Roughness'].default_value = .85
stage = bpy.data.collections.new('Stage'); sc.collection.children.link(stage)
gme = bpy.data.meshes.new('ground'); gme.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)]); gme.materials.append(gm); stage.objects.link(bpy.data.objects.new('ground', gme))
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); stage.objects.link(cam); sc.camera = cam
VIEWS = {'front34': ((3.9, -5.2, 1.55), (0, -.05, .62), 50), 'rear34': ((3.9, 5.3, 1.75), (0, .1, .66), 50), 'side': ((8.5, 0, 1.05), (0, 0, .68), 60),
         'front': ((0, -8, 1.0), (0, 0, .68), 75), 'rear': ((0, 8, 1.1), (0, 0, .7), 75), 'top': ((2.5, -4.5, 5.2), (0, 0, .6), 50),
         'wheel': ((2.6, -2.3, .75), (.85, -1.45, .45), 60), 'nose': ((1.5, -4.3, .95), (.35, -2.0, .60), 60), 'badge': ((.25, -3.2, .75), (0, -2.35, .565), 70), 'boot': ((-.35, 4.0, 1.05), (0, 2.35, .82), 60), 'cabin': ((2.6, -1.6, 1.55), (.3, .1, 1.05), 45), 'tail': ((1.9, 4.2, 1.15), (.35, 2.0, .72), 55),
         'bed': ((1.9, 4.0, 2.6), (0, 1.7, .8), 45), 'door': ((3.2, -.9, .9), (.9, -.1, .75), 50), 'gate': ((2.4, 3.6, 1.7), (.6, 1.9, 1.15), 60)}
FROM = {**dict.fromkeys(('nose', 'badge'), (0, ROWS[0][0] + 2.285, B.BADGES[0] - .565)), **dict.fromkeys(('boot', 'tail', 'gate'), (0, ROWS[-1][0] - 2.31, B.BADGES[2] - .905)), 'wheel': (0, AXF + 1.42, 0), 'cabin': (0, *B.CABIN)}
if B.VIEWS: VIEWS, FROM = B.VIEWS, {}
sc.render.engine = 'CYCLES'; sc.cycles.samples = 64; sc.cycles.use_denoising = True; sc.cycles.transparent_max_bounces = 16
sc.render.resolution_x, sc.render.resolution_y = 1280, 720; sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
def look(v):
    p, t, f = VIEWS[v]; g_ = max(1, (ROWS[-1][0] - ROWS[0][0]) / 4.6, ROWS[10][1] / 1.5) if v in ('front34', 'rear34', 'side', 'front', 'rear', 'top') else 1; p = Vector(p) * g_; t = Vector(t) * g_; w = Vector(FROM.get(v, (0, 0, 0))); p += w; t += w; cam.location = p; cam.data.lens = f; cam.rotation_euler = (Vector(t) - Vector(p)).to_track_quat('-Z', 'Y').to_euler()
look('front34')
if opt('--save'): bpy.ops.wm.save_as_mainfile(filepath=opt('--save'), compress=True)
if SHOTS:
    pf = bpy.context.preferences.addons['cycles'].preferences
    pf.compute_device_type = 'OPTIX'; pf.refresh_devices()
    for d in pf.devices: d.use = d.type == 'OPTIX'
    sc.cycles.device = 'GPU'
    for v in SHOTS: look(v); sc.render.filepath = os.path.join(WORK, f'{v}.png'); bpy.ops.render.render(write_still=True)
