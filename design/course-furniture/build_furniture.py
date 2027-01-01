# The Big Splash course furniture: hole sign (and its numerals), bench, ball washer, bin, bunker rake, yardage posts and tee
# marker, on every course (OTGAmenities.cpp). Made whole by this script.
# blender --background --factory-startup --python build_furniture.py -- <work folder> [--shots a,b] [--save f.blend] [--look links] [--game <folder>]
# Front faces +X, up +Z, metres, the ground at z = 0; what goes in the ground is below it.
# --set range, puttputt or boats: the driving range's bays, the putt-putt's things or Sink the boats.
# --game writes <Piece>_<n>.fbx (n: 0 the whole one, 1-3 simpler) and wood.png, for unreal/make_furniture.py.
import bpy, bmesh, sys, os, math
import numpy as np
from mathutils import Vector, Matrix, Euler
HERE = os.path.dirname(os.path.abspath(__file__)); A = sys.argv[sys.argv.index('--') + 1:]; WORK = A[0]; os.makedirs(WORK, exist_ok=True)
opt = lambda k, d=None: A[A.index(k) + 1] if k in A else d
bpy.ops.wm.read_factory_settings(use_empty=True)
LOOKS = {'parkland': ((.117, .054, .023), (.011, .047, .035)), 'links': ((.126, .102, .071), (.012, .032, .079)), 'desert': ((.158, .057, .023), (.105, .031, .012)), 'warm': ((.189, .102, .043), (.012, .084, .068))}
TIMBER, ENAMEL = LOOKS[opt('--look', 'parkland')]

# ---------------------------------------------------------------- materials
def spots(n, r, a, b): v = np.real(np.fft.ifft2(np.fft.fft2(r.randn(n, n)) * np.exp(-(np.fft.fftfreq(n) * n / a) ** 2 - (np.fft.fftfreq(n)[:, None] * n / b) ** 2))); return v / v.std()
def tufts(n, r):
    """woven turf from above: short fibres every way, over loops in rows"""
    y, x = np.mgrid[0:n, 0:n] / n; f = np.maximum(np.maximum(spots(n, r, 60, 300), spots(n, r, 300, 60)), np.maximum(spots(n, r, 190, 190), spots(n, r, 230, 120))) - 1.0
    return np.clip(.46 + .17 * f + .05 * np.sin(2 * math.pi * 128 * y) + .035 * spots(n, r, 9, 9), 0, 1)
def grit(n, r): return np.clip(.55 + .05 * spots(n, r, 400, 400) + .045 * spots(n, r, 14, 14) + .03 * spots(n, r, 6, 500) - .22 * np.clip(spots(n, r, 150, 150) - 2.4, 0, 1), 0, 1)
def wood(n=1024):
    """a square metre of planed timber, the grain along u: how light (red), and how high (green); turf in blue and concrete in alpha"""
    r = np.random.RandomState(4); y, x = np.mgrid[0:n, 0:n] / n; t = 2 * math.pi
    def noise(fx, fy, k=10):                                        # (repeats at the edges)
        o = 0
        for _ in range(k): o = o + np.sin(t * (r.randint(0, fx + 1) * x + r.randint(-fy, fy + 1) * y) + r.uniform(0, t))
        return o / math.sqrt(k)
    warp = .030 * noise(2, 3) + .010 * noise(5, 6); rings = np.zeros((n, n))
    for f, a in ((13, 1.), (29, .7), (61, .45)): rings += a * np.sin(t * f * y + (3 + f * .5) * warp * t + r.uniform(0, t))
    spec = np.fft.fft2(r.randn(n, n)); fy, fx = np.meshgrid(np.fft.fftfreq(n) * n, np.fft.fftfreq(n) * n, indexing='ij')
    streak = np.real(np.fft.ifft2(spec * np.exp(-(fx / 7) ** 2 - (fy / 190) ** 2))); streak /= streak.std()
    pores = np.real(np.fft.ifft2(np.fft.fft2(r.randn(n, n)) * np.exp(-(fx / 26) ** 2 - (fy / 420) ** 2))); pores = np.clip(pores / pores.std() - 1.5, 0, 2)
    light = .62 + .085 * rings + .055 * streak - .16 * pores + .035 * noise(3, 5); height = .6 + .10 * rings + .06 * streak - .28 * pores
    im = bpy.data.images.new('wood', n, n, alpha=True); im.colorspace_settings.name = 'Non-Color'; q = np.ones((n, n, 4), np.float32); q[..., 0] = np.clip(light, 0, 1); q[..., 1] = np.clip(height, 0, 1); q[..., 2] = tufts(n, r); q[..., 3] = grit(n, r); im.alpha_mode = 'CHANNEL_PACKED'
    im.pixels.foreach_set(q.ravel()); im.filepath_raw = os.path.join(opt('--game') or WORK, 'wood.png'); im.file_format = 'PNG'; os.makedirs(opt('--game') or WORK, exist_ok=True); im.save(); return im
WOOD = wood(); LOGO = bpy.data.images.load(os.path.join(HERE, 'logo.png')); LOGO.pack(); WOOD.pack()
MATS = {}      # name: the material to look at, what it is for the game (0 as coloured, 1 enamel, 3 timber), colour, roughness, metal
def mat(name, rgb, rough, metal=0., kind=0, coat=0.):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal; b.inputs['Coat Weight'].default_value = coat
    if kind == 3:
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = WOOD; s = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(t.outputs[0], s.inputs[0]); a = nt.nodes.new('ShaderNodeAttribute'); a.attribute_name = 'Col'
        mx = nt.nodes.new('ShaderNodeVectorMath'); mx.operation = 'MULTIPLY'; mx.inputs[1].default_value = rgb; nt.links.new(a.outputs[0], mx.inputs[0])
        sc = nt.nodes.new('ShaderNodeVectorMath'); sc.operation = 'SCALE'; k = nt.nodes.new('ShaderNodeMath'); k.operation = 'MULTIPLY_ADD'; k.inputs[1].default_value = 2.6; k.inputs[2].default_value = -.6
        nt.links.new(s.outputs[0], k.inputs[0]); nt.links.new(mx.outputs[0], sc.inputs[0]); nt.links.new(k.outputs[0], sc.inputs['Scale']); nt.links.new(sc.outputs[0], b.inputs['Base Color'])
        bp = nt.nodes.new('ShaderNodeBump'); bp.inputs['Distance'].default_value = .0012; nt.links.new(s.outputs[1], bp.inputs['Height']); nt.links.new(bp.outputs[0], b.inputs['Normal'])
    if kind in (4, 5):                                             # turf, concrete: as coloured, over their own pattern
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = WOOD; k = nt.nodes.new('ShaderNodeMath'); k.operation = 'MULTIPLY_ADD'; k.inputs[1].default_value, k.inputs[2].default_value = ((2.6, -.35) if kind == 4 else (1.6, .10)); sc = nt.nodes.new('ShaderNodeVectorMath'); sc.operation = 'SCALE'; sc.inputs[0].default_value = rgb; s = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(t.outputs[0], s.inputs[0])
        nt.links.new(s.outputs[2] if kind == 4 else t.outputs[1], k.inputs[0]); nt.links.new(k.outputs[0], sc.inputs['Scale']); nt.links.new(sc.outputs[0], b.inputs['Base Color']); bp = nt.nodes.new('ShaderNodeBump'); bp.inputs['Distance'].default_value = .004 if kind == 4 else .0008; nt.links.new(k.outputs[0], bp.inputs['Height']); nt.links.new(bp.outputs[0], b.inputs['Normal'])
    if name == 'logo': t = nt.nodes.new('ShaderNodeTexImage'); t.image = LOGO; nt.links.new(t.outputs[0], b.inputs['Base Color'])
    MATS[name] = (m, kind, rgb, rough, metal)
mat('timber', TIMBER, .58, kind=3); mat('enamel', ENAMEL, .24, kind=1, coat=.5)
mat('iron', (.016, .018, .018), .46, .2); mat('bronze', (.30, .175, .065), .34, .45); mat('cream', (.74, .69, .54), .34); mat('steel', (.42, .43, .43), .28, .45)
mat('dark', (.006, .006, .006), .85); mat('cloth', (.66, .66, .62), .92); mat('stone', (.23, .215, .19), .9); mat('red', (.42, .018, .012), .4); mat('white', (.74, .73, .68), .4); mat('blue', (.016, .075, .36), .4); mat('logo', (1, 1, 1), .22)
mat('figure', (.74, .69, .54), .34, kind=1); mat('turf', (.020, .085, .022), .95, kind=4); mat('turfdark', (.013, .046, .017), .95, kind=4); mat('turfwhite', (.55, .56, .52), .95, kind=4); mat('concrete', (.30, .29, .27), .88, kind=5); mat('rubber', (.014, .014, .015), .78); mat('ball', (.80, .80, .77), .26); mat('ballyellow', (.80, .62, .03), .28); mat('navy', (.010, .024, .075), .55); mat('chrome', (.62, .63, .64), .20, .6)
mat('stonewall', (.30, .275, .24), .92, kind=5); mat('rock', (.17, .155, .14), .93, kind=5); mat('soil', (.050, .030, .018), .97, kind=4); mat('leaf', (.030, .105, .018), .55); mat('lily', (.030, .13, .030), .38); mat('pink', (.80, .30, .42), .5); mat('stamen', (.85, .52, .03), .6); mat('window', (.020, .045, .075), .08); mat('shingle', (.24, .040, .022), .78, kind=5); mat('stucco', (.70, .67, .58), .9, kind=5); mat('sail', (.78, .74, .62), .85); mat('lamp', (.95, .72, .30), .3); mat('water', (.012, .070, .105), .06)

# ---------------------------------------------------------------- tools
Q = 1.; PARTS = {}; RND = np.random.RandomState(1)
seg = lambda n, lo=4: max(lo, int(round(n * Q)))
def add(m, V, N, F, UV, tint=1.):
    p = PARTS.setdefault(m, ([], [], [], [], [])); o = len(p[0]); p[0].extend(V); p[1].extend(N); p[2].extend([i + o for i in f] for f in F); p[3].extend(UV); p[4].extend([tint] * len(V))
def add_bm(m, bm, M=None, smooth=40., outward=True):
    """into the parts: smooth but over edges sharper than `smooth`; the grain along its longest side"""
    if outward: bmesh.ops.recalc_face_normals(bm, faces=bm.faces)      # (not for lettering, right as it comes: it turned S, G and 0 inside out)
    bm.normal_update(); lim = math.cos(math.radians(smooth)); M = M or Matrix(); R = M.to_3x3(); V, N, F, UV = [], [], [], []
    e = [max(v.co[i] for v in bm.verts) - min(v.co[i] for v in bm.verts) for i in range(3)]; g = int(np.argmax(e)); off = RND.uniform(0, 1, 2); tint = RND.uniform(.86, 1.12) if MATS[m][1] == 3 else RND.uniform(.72, 1.22) if m.startswith('stone') or m in ('leaf', 'rock') else 1.; sc_ = {4: 2., 5: .6}.get(MATS[m][1], 1.)
    for f in bm.faces:
        ids = []; a = [abs(c) for c in f.normal]; a[g] = min(a[g], .5); o = [i for i in range(3) if i != g]; across = o[0] if a[o[1]] >= a[o[0]] else o[1]
        for l in f.loops:
            n = Vector()
            for h in l.vert.link_faces:
                if h.normal.dot(f.normal) >= lim: n += h.normal * h.calc_area()
            n = n.normalized() if n.length > 1e-12 else f.normal; c = l.vert.co; ids.append(len(V)); V.append((M @ c)[:]); N.append((R @ n).normalized()[:]); UV.append((sc_ * c[g] + off[0], sc_ * c[across] + off[1]))
        F.append(ids)
    add(m, V, N, F, UV, tint); bm.free()
def at(loc=(0, 0, 0), rot=(0, 0, 0)): return Matrix.Translation(loc) @ Euler(rot).to_matrix().to_4x4()
def rbox(m, size, loc, rot=(0, 0, 0), r=.006, n=2, taper=None):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
        if taper and v.co.z > 0: v.co.x *= taper[0]; v.co.y *= taper[1]
    if r and Q > .3: bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(r, min(size) * .49), segments=n if Q > .7 else 1, profile=.5, affect='EDGES')
    add_bm(m, bm, at(loc, rot), 50)
def slab(m, P, x0, x1, r=.004, loc=(0, 0, 0)):
    """an outline (y, z) made solid from x0 to x1, its edges eased"""
    bm = bmesh.new(); f = bm.faces.new([bm.verts.new((x0, y, z)) for y, z in P]); e = bmesh.ops.extrude_face_region(bm, geom=[f])
    for v in e['geom']:
        if isinstance(v, bmesh.types.BMVert): v.co.x = x1
    bm.normal_update()
    if r and Q > .3: bmesh.ops.bevel(bm, geom=[k for k in bm.edges if abs(k.verts[0].co.x - k.verts[1].co.x) < 1e-6], offset=r, segments=2 if Q > .7 else 1, profile=.5, affect='EDGES')
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4]); add_bm(m, bm, (loc if isinstance(loc, Matrix) else at(loc)), 35)
def lathe(m, prof, M=None, n=40, smooth=35.):
    """a profile of (radius, height) turned about z"""
    n = seg(n, 6); bm = bmesh.new(); R = []
    if Q < .3 and len(prof) > 8: prof = prof[::2] + ([prof[-1]] if len(prof) % 2 == 0 else [])
    for r, z in prof: R.append([bm.verts.new((0, 0, z))] * n if r < 1e-6 else [bm.verts.new((r * math.cos(a), r * math.sin(a), z)) for a in np.linspace(0, 2 * math.pi, n, endpoint=False)])
    for p, q in zip(R, R[1:]):
        for i in range(n):
            f = list(dict.fromkeys([p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]]))
            if len(f) > 2: bm.faces.new(f)
    add_bm(m, bm, M, smooth)
def tube(m, pts, r, n=10, wide=None, closed=False, up=(0, 1, 0)):
    """a rod along some points; `wide`: a flat bar, this across `up`"""
    P = [Vector(p) for p in pts]; n = 4 if wide else seg(n, 3); bm = bmesh.new(); R = []; k = len(P)
    if Q < .7 and k > 6 and not closed: P = P[::2] + ([P[-1]] if k % 2 == 0 else []); k = len(P)
    for i, p in enumerate(P):
        t = ((P[(i + 1) % k] - P[i - 1]) if closed else (P[min(i + 1, k - 1)] - P[max(i - 1, 0)])).normalized(); s = Vector(up); s = (s - t * s.dot(t)).normalized() if abs(s.dot(t)) < .98 else t.orthogonal().normalized(); u = t.cross(s)
        R.append([bm.verts.new(p + s * a * (wide or 0) / 2 + u * b * r) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))] if wide else [bm.verts.new(p + (s * math.cos(a) + u * math.sin(a)) * r) for a in np.linspace(0, 2 * math.pi, n, endpoint=False)])
    for p, q in list(zip(R, R[1:])) + ([(R[-1], R[0])] if closed else []):
        for i in range(n): bm.faces.new((p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]))
    if not closed: bm.faces.new(R[0]); bm.faces.new(R[-1])
    if wide and Q > .7: bmesh.ops.bevel(bm, geom=[e for e in bm.edges if e.calc_face_angle(0) > .8], offset=min(r, wide) * .3, segments=2, profile=.5, affect='EDGES')
    add_bm(m, bm, None, 50)
def bend(P, k=6):
    P = np.array(P, float); k = seg(k, 2); W = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); out = []
    for i in range(1, len(W) - 2):
        for s in np.linspace(0, 1, k, endpoint=False): out.append(tuple(.5 * (2 * W[i] + (W[i + 1] - W[i - 1]) * s + (2 * W[i - 1] - 5 * W[i] + 4 * W[i + 1] - W[i + 2]) * s * s + (3 * W[i] - W[i - 1] - 3 * W[i + 1] + W[i + 2]) * s ** 3)))
    return out + [tuple(P[-1])]
FONT = bpy.data.fonts.load(os.path.join(bpy.utils.resource_path('LOCAL'), 'datafiles', 'fonts', 'Inter.woff2'))
def text(m, txt, height, loc, deep=.004, bold=.022, space=1., M=None):
    """raised lettering facing +X, `height` its capitals'; `loc` the middle of it"""
    if Q < .3 and height < .05: return
    cu = bpy.data.curves.new('t', 'FONT'); cu.font = FONT; cu.body = txt; cu.size = height / .530; cu.align_x = 'CENTER'; cu.space_character = space; cu.resolution_u = 4 if Q > .7 and height > .08 else 2 if Q > .3 else 1
    cu.offset = height * bold; b = min(deep * .35, height * .012) if Q > .7 and height > .2 else 0; cu.extrude = deep / 2 - b; cu.bevel_depth = b; cu.bevel_resolution = 1
    o = bpy.data.objects.new('t', cu); bpy.context.collection.objects.link(o); me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); bm = bmesh.new(); bm.from_mesh(me); bpy.data.objects.remove(o)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=height * 2e-4)
    for v in bm.verts: x, y, z = v.co; v.co = (z + deep / 2, x, y - height / 2)
    add_bm(m, bm, (M or Matrix()) @ at(loc), 30, False)
def badge(loc, r, M=None):
    M = (M or Matrix()) @ at(loc); T = M @ Matrix.Rotation(math.pi / 2, 4, 'Y'); n = seg(40, 10); lathe('bronze', [(r, -.012), (r, .003), (r * .97, .0055), (r * .90, .006), (r * .87, .0035)], T, 40)
    if Q < .2: return
    a = np.linspace(0, 2 * math.pi, n, endpoint=False); P = [(.004, 0, 0)] + [(.004, r * .89 * math.cos(t), r * .89 * math.sin(t)) for t in a]; nm = (M.to_3x3() @ Vector((1, 0, 0)))[:]
    add('logo', [(M @ Vector(p))[:] for p in P], [nm] * len(P), [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)], [(.5 + p[1] / r / .89 / 2, .5 + p[2] / r / .89 / 2) for p in P])
def bolt(loc, r=.009, M=None): 
    if Q > .3: lathe('iron', [(r * 1.5, 0), (r * 1.5, .0015), (r, .002), (r * .95, .005), (r * .6, .0065), (0, .007)], (M or Matrix()) @ at(loc) @ Matrix.Rotation(math.pi / 2, 4, 'Y'), 12)

# ---------------------------------------------------------------- the pieces
def arch(w, z0, z1, rise, corner=.02):
    """a board's outline with an arched top"""
    n = seg(24, 6); P = [(-w / 2 + corner, z0), (w / 2 - corner, z0)] + [(w / 2 - corner + corner * math.sin(a), z0 + corner - corner * math.cos(a)) for a in np.linspace(0, math.pi / 2, seg(5, 2))[1:]]
    top = [(y, z1 + rise * (1 - (2 * y / w) ** 2) ** 1.0) for y in np.linspace(w / 2, -w / 2, n)]
    return P + top + [(-w / 2 + corner - corner * math.cos(a), z0 + corner - corner * math.sin(a)) for a in np.linspace(0, math.pi / 2, seg(5, 2))[:-1]]
def sign():
    for s in (-1, 1):
        y = s * .475; rbox('timber', (.092, .092, 1.62), (0, y, .53), r=.010)
        rbox('bronze', (.104, .104, .018), (0, y, 1.346), r=.005); rbox('bronze', (.100, .100, .030), (0, y, 1.369), r=.003, taper=(.10, .10))
        rbox('iron', (.108, .108, .13), (0, y, .045), r=.008); rbox('stone', (.20, .20, .10), (0, y, .000), r=.02)
        for z in (.70, 1.10): bolt((.046, y, z), .010); rbox('iron', (.050, .030, .045), (0, s * .420, z), r=.004)
    slab('timber', arch(.84, .565, 1.215, .085), -.030, .024, .007)
    for z in (.72, .875, 1.03): rbox('dark', (.004, .80, .006), (-.0295, 0, z), r=0)                       # the planks' joints, behind
    rbox('timber', (.040, .86, .070), (0, 0, .455), r=.007)                                              # a rail under it
    rim = arch(.75, .615, 1.180, .076, .03); slab('enamel', rim, .010, .030, .003)
    tube('bronze', [(.030, y, z) for y, z in rim], .0055, 8, closed=True, up=(1, 0, 0)); inner = arch(.715, .634, 1.160, .072, .022)
    if Q > .3: tube('cream', [(.0300, y, z) for y, z in inner], .0016, 4, closed=True, up=(1, 0, 0))
    rbox('bronze', (.005, .006, .30), (.0315, .085, .845), r=.0015)
    text('cream', 'HOLE', .036, (.030, -.150, 1.065), .003, space=1.25); text('cream', 'PAR', .036, (.030, .225, 1.065), .003, space=1.25)
    for y in (-.150, .225): rbox('bronze', (.003, .13, .0035), (.0305, y, 1.030), r=0)
    badge((.032, 0, 1.232), .066)
def digit(d): text('figure', str(d), 1., (0, 0, 0), .06, .024)
def bench():
    global Q
    q = Q; Q = 1.; S = bend([(.265, 0, .405), (.248, 0, .437), (.14, 0, .442), (-.05, 0, .424), (-.165, 0, .425), (-.222, 0, .475), (-.255, 0, .60), (-.292, 0, .75), (-.335, 0, .885)], 12); Q = q
    S = np.array([(p[0], p[2]) for p in S]); L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(S, axis=0), axis=1))]; pos = lambda t: np.array([np.interp(t, L, S[:, 0]), np.interp(t, L, S[:, 1])])
    N_ = 11; step = (L[-1] - .012) / N_; bent = None
    for i in range(N_):
        t = .006 + step * (i + .5); p = pos(t); d = pos(min(L[-1], t + .02)) - pos(max(0, t - .02)); a = math.atan2(d[1], d[0])      # (d runs from the front lip up the back)
        if .47 < t < .56: a -= .10
        w = step - .011; rbox('timber', (w, 1.80, .030), (p[0], 0, p[1]), (0, -a, 0), .009, 3)
        if i == N_ - 1: bent = (p, a)
    off = lambda t, o: (lambda p, d: p + np.array([-d[1], d[0]]) / np.hypot(*d) * o)(pos(t), pos(min(L[-1], t + .02)) - pos(max(0, t - .02)))
    for y in (-.70, 0, .70):
        c = [off(t, .030) for t in np.linspace(.01, L[-1] - .01, seg(26, 9))]; tube('iron', [(p[0], y, p[1]) for p in c], .010, wide=.048)      # under the slats
        # (off() is to the left of the way it runs, front to back: under the seat and behind the back)
        for P in ([(.235, y, .400), (.205, y, .30), (.215, y, .16), (.262, y, .010)], [(-.215, y, .415), (-.205, y, .30), (-.245, y, .15), (-.325, y, .010)]): tube('iron', bend(P, 6), .013, wide=.050)
        tube('iron', bend([(.208, y, .235), (.10, y, .325), (-.04, y, .345), (-.13, y, .315), (-.212, y, .225)], 5), .009, wide=.038)
        for x in (.268, -.332): lathe('iron', [(.001, 0), (.046, 0), (.046, .010), (.030, .016), (.0, .018)], at((x, y, 0)), 20)
        if y:
            tube('iron', bend([(.225, y, .415), (.262, y, .50), (.255, y, .60), (.215, y, .640)], 6), .011, wide=.044); tube('iron', bend([(.23, y, .640), (.05, y, .652), (-.12, y, .645), (-.262, y, .615)], 5), .008, wide=.040)
            rbox('timber', (.44, .066, .026), (.035, y, .668), (0, -.035, 0), .010, 3)
            a = np.linspace(.3, 5.4, seg(18, 6)); tube('iron', [(.232 - .020 * k * .16 + (.050 - .006 * k) * math.cos(k), y, .565 + (.050 - .006 * k) * math.sin(k)) for k in a], .006, wide=.030) if Q > .3 else None      # a scroll
    p, a = bent; M = at((p[0], 0, p[1]), (0, -a, 0)) @ Matrix.Rotation(math.pi / 2, 4, 'Y') @ Matrix.Rotation(math.pi, 4, 'Y')
    F = Matrix.Translation((p[0], 0, p[1])) @ Matrix.Rotation(-(a - math.pi / 2), 4, 'Y')                      # +X out of the back slat, towards who sits
    rbox('bronze', (.004, .32, .046), F @ Vector((.0165, 0, 0)), F.to_euler(), r=.0018); text('dark', 'BIG SPLASH', .017, (.0186, 0, 0), .0012, .03, 1.25, F)
    for y in (-.145, .145): bolt((.0185, y, 0), .003, F)
def washer():
    lathe('stone', [(0, .040), (.168, .040), (.180, .030), (.19, -.10)], None, 32); lathe('iron', [(.105, .038), (.105, .052), (.085, .060), (.052, .070), (.036, .085), (.033, .12), (.033, .70), (.040, .72), (.062, .745), (.085, .760)], None, 32)
    for a in range(4): lathe('steel', [(.010, 0), (.010, .007), (0, .009)], at((.086 * math.cos(a * math.pi / 2 + .78), .086 * math.sin(a * math.pi / 2 + .78), .052)), 6)
    lathe('enamel', [(.060, .752), (.092, .760), (.106, .785), (.110, .83), (.112, .96), (.118, 1.03), (.124, 1.065)], None, 48); lathe('bronze', [(.124, 1.062), (.132, 1.066), (.134, 1.078), (.132, 1.092), (.124, 1.096)], None, 48)
    lathe('enamel', [(.126, 1.094), (.122, 1.115), (.106, 1.143), (.078, 1.166), (.045, 1.178), (.034, 1.180)], None, 48); lathe('bronze', [(.036, 1.176), (.036, 1.190), (.026, 1.198), (.014, 1.200)], None, 28)
    lathe('steel', [(.0085, 1.19), (.0085, 1.315)], None, 12); lathe('iron', [(.012, 1.300), (.030, 1.306), (.043, 1.326), (.045, 1.345), (.038, 1.366), (.020, 1.379), (0, 1.382)], None, 28)      # the plunger's knob
    badge((.1125, 0, .915), .050); lathe('bronze', [(.1125, .775), (.1150, .779), (.1125, .783)], None, 40)
    tube('iron', bend([(0, .105, 1.02), (0, .150, 1.035), (0, .185, 1.015)], 4), .008, 8, up=(1, 0, 0)); c = Vector((0, .190, .985)); tube('steel', [c + Vector((.040 * math.cos(a), 0, .040 * math.sin(a))) for a in np.linspace(0, 2 * math.pi, seg(22, 7), endpoint=False)], .0045, 8, closed=True)
    n, k = seg(30, 8), seg(22, 5); bm = bmesh.new(); G = []                                                 # the towel through the ring, in folds
    for j in range(k):
        t = j / (k - 1); w = .032 + .085 * min(1, t * 2.4) ** .6; r = []
        for i in range(n + 1):
            u = i / n * 2 * math.pi; fold = 1 + (.10 + .20 * t) * math.sin(u * 5 + .6) + .08 * t * math.sin(u * 3 + 2 * t); r.append(bm.verts.new((w * fold * math.cos(u), .190 + (.018 + .016 * t) * fold * math.sin(u), .962 - .40 * t - .014 * t * math.sin(u * 2 + 1))))
        G.append(r)
    for p, q in zip(G, G[1:]):
        for i in range(n): bm.faces.new((p[i], p[i + 1], q[i + 1], q[i]))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5); bm.faces.new([v for v in G[-1] if v.is_valid]); bm.faces.new([v for v in G[0] if v.is_valid][::-1]); add_bm('cloth', bm, None, 70)
    rbox('iron', (.075, .100, .012), (0, -.155, .845), r=.003); rbox('enamel', (.080, .085, .060), (0, -.165, .880), r=.008)      # a little box of tees
    for i in range(7 if Q > .7 else 0): x, y = -.024 + .024 * (i % 3), -.185 + .022 * (i // 3); lathe(('cream', 'white', 'timber')[i % 3], [(.0022, 0), (.0022, .040), (.0065, .046), (.0065, .048), (0, .046)], at((x, y, .895), (.12 * (i % 3 - 1), .09 * (i // 3 - 1), 0)), 8)
def bin_():
    lathe('dark', [(0, .10), (.195, .10), (.205, .70), (.19, .70), (.185, .55), (0, .55)], None, 32); lathe('iron', [(.215, .045), (.222, .05), (.222, .10), (.20, .105), (.20, .06), (0, .06)], None, 36)
    for k in range(3): a = k * 2.094; lathe('iron', [(.026, -.02), (.026, .012), (.016, .02), (.016, .06)], at((.17 * math.cos(a), .17 * math.sin(a), 0)), 12)
    for k in range(18): M = Matrix.Rotation(k * math.pi / 9, 4, 'Z') @ at((.226, 0, .390)); bx = (.022, .068, .640); p = M @ Vector((0, 0, 0)); rbox('timber', bx, p, M.to_euler(), .006, 2)
    for z in (.165, .615): lathe('bronze', [(.2385, z - .017), (.2425, z - .015), (.2425, z + .015), (.2385, z + .017)], None, 54)
    lathe('iron', [(.205, .705), (.245, .705), (.250, .712), (.245, .722), (.205, .722)], None, 48)
    for k in range(4): a = k * math.pi / 2 + math.pi / 4; tube('iron', [(.212 * math.cos(a), .212 * math.sin(a), z) for z in (.71, .90)], .010, 8)
    lathe('enamel', [(.236, .872), (.262, .872), (.268, .880), (.262, .895), (.225, .930), (.165, .962), (.09, .981), (.03, .986), (0, .986)], None, 48); lathe('dark', [(.236, .873), (.20, .90), (0, .92)], None, 32)
    lathe('bronze', [(.030, .984), (.026, .992), (.012, 1.000), (.014, 1.012), (.022, 1.024), (.014, 1.038), (0, 1.041)], None, 24); badge((.2410, 0, .405), .060)
def rake():
    H = lambda t: Vector((-.205 + t * 1.685, 0, .083 - .058 * t)); tube('enamel', [H(t) for t in np.linspace(.04, .80, 5)], .0135, 12); tube('iron', [H(.78), H(.985)], .0165, 12); tube('iron', [H(.985), H(1.)], .013, 12)
    for t in np.linspace(.80, .965, 7 if Q > .7 else 0): lathe('dark', [(.0165, -.002), (.0180, 0), (.0165, .002)], Matrix.Translation(H(t)) @ Matrix.Rotation(math.pi / 2 + .034, 4, 'Y'), 12)
    tube('steel', [H(.0), H(.10)], .0170, 12); arc = lambda y: -.215 - .055 * (1 - (y / .30) ** 2) + .03
    tube('iron', [(arc(y), y, .074) for y in np.linspace(-.30, .30, seg(17, 7))], .011, wide=.034, up=(1, 0, 0)); tube('iron', [(arc(y) + .012, y, .083) for y in np.linspace(-.28, .28, seg(15, 5))], .007, 6)
    for y in np.linspace(-.29, .29, 23 if Q > .3 else 11): lathe('iron', [(.0065, .072), (.0055, .035), (.0022, .002), (0, .001)], at((arc(y), y, 0)), 8)
    for s in (-1, 1): tube('steel', bend([(-.06, 0, .080), (-.13, s * .06, .083), (arc(.15), s * .15, .086)], 4), .0045, 6)
def post(n):
    band = {100: 'red', 150: 'white', 200: 'blue'}[n]; w = .150; rbox('timber', (.075, w, .86), (0, 0, .28), r=.008); rbox('timber', (.075, w, .036), (0, 0, .728), r=.004, taper=(.62, .80))
    rbox(band, (.083, w + .008, .150), (0, 0, .600), r=.005, n=2)
    for z in (.518, .682): rbox('bronze', (.086, w + .011, .010), (0, 0, z), r=.002)
    text('dark' if n == 150 else 'white', str(n), .054, (.0410, 0, .600), .006, .03, 1.04); text('dark' if n == 150 else 'white', str(n), .054, (.0410, 0, .600), .006, .03, 1.04, Matrix.Rotation(math.pi, 4, 'Z'))
def marker():
    lathe('timber', [(0, -.030), (.086, -.030), (.090, .004), (.091, .020), (.086, .030), (.074, .034), (.060, .034)], None, 40); lathe('bronze', [(.073, .032), (.075, .037), (.073, .044), (.066, .047), (.056, .046), (.050, .040)], None, 40)
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=6 if Q > .7 else 4 if Q > .3 else 3, radius=1); k = np.arange(252) + .5; ph = np.arccos(1 - 2 * k / 252); th = math.pi * (1 + 5 ** .5) * k; D = np.c_[np.cos(th) * np.sin(ph), np.sin(th) * np.sin(ph), np.cos(ph)]
    V = np.array([v.co[:] for v in bm.verts]); d = np.arccos(np.clip(V @ D.T, -1, 1)).min(1) / .102; h = np.where(d < 1, -.030 * (1 - d ** 2) ** .8, 0) if Q > .3 else 0 * d
    for v, q, e in zip(bm.verts, V, h): v.co = Vector(q * .068 * (1 + e)) + Vector((0, 0, .090))
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < .034], context='VERTS'); add_bm('enamel', bm, None, 60)
PIECES = {'TeeSign': sign, 'Bench': bench, 'BallWasher': washer, 'Bin': bin_, 'Rake': rake, 'Yards100': lambda: post(100), 'Yards150': lambda: post(150), 'Yards200': lambda: post(200), 'TeeMarker': marker, **{f'Digit{d}': (lambda d=d: digit(d)) for d in range(10)}}

PLACES = {'TeeSign': (0, 0, 0), 'Bench': (0, 2.1, 0), 'BallWasher': (0, -1.4, 0), 'Bin': (0, -2.3, 0), 'Rake': (1.0, 2.6, 0), 'Yards100': (.5, 3.8, 0), 'Yards150': (.5, 4.2, 0), 'Yards200': (.5, 4.6, 0), 'TeeMarker': (1.2, -.6, 0)}
VIEWS = {'set': ((6.2, -1.2, 1.9), (0, .55, .55), 38), 'sign': ((2.3, -.75, 1.25), (0, 0, .78), 50), 'panel': ((1.25, .25, 1.05), (0, 0, .93), 55), 'bench': ((2.6, 3.4, 1.35), (0, 2.1, .45), 50), 'benchside': ((.5, 4.6, .9), (0, 2.1, .45), 55), 'washer': ((1.7, -.7, 1.35), (0, -1.38, .82), 60), 'bin': ((1.9, -2.9, 1.3), (0, -2.3, .5), 55), 'rake': ((2.2, 1.6, .9), (1.45, 2.6, .05), 45), 'posts': ((2.4, 3.7, .95), (.5, 4.2, .42), 55), 'marker': ((1.75, -.95, .33), (1.2, -.6, .07), 60), 'back': ((-2.4, -1.2, 1.5), (0, .3, .75), 40), 'plaque': ((.55, 2.35, 1.0), (-.3, 2.1, .82), 70)}
COPIES = []; NUMBERS = [(int(opt('--hole', 7)), 0, 0, -.150, .850, .26), (int(opt('--par', 4)), 0, 0, .225, .850, .26)]      # (value, turned, x, y, z, size)
if opt('--set'): exec(compile(open(os.path.join(HERE, opt('--set') + '.py'), encoding='utf8').read(), opt('--set') + '.py', 'exec'))

# ---------------------------------------------------------------- objects
def make(name, lod=0):
    global Q, PARTS, RND
    Q = (1., .5, .25, .15)[lod]; PARTS = {}; RND = np.random.RandomState(sum(map(ord, name))); PIECES[name](); V, N, F, UV, C_, K, S = [], [], [], [], [], [], []
    for k, (v, n, f, uv, t) in PARTS.items():
        o = len(V); V += v; N += n; F += [[i + o for i in q] for q in f]; UV += uv; m = MATS[k]; S += [k] * len(f); w = m[1] == 3; C_ += [([q * .72] * 3 if w else [1., 1., 1.] if m[1] == 1 else [min(1, c * q) for c in m[2]]) for q in t]; K += [(m[3], m[4], m[1])] * len(v)
    me = bpy.data.meshes.new(name); me.from_pydata(V, [], F); me.polygons.foreach_set('use_smooth', [True] * len(F)); me.normals_split_custom_set_from_vertices(N); ix = np.array([l.vertex_index for l in me.loops]); names = list(PARTS)
    uv0 = np.array(UV, np.float32)[ix]
    if opt('--set') == 'boats':
        # Solid colours need no grain direction. Project along the dominant face
        # normal so the little rigging end caps also have usable tangent space.
        axes = np.argmax(np.abs([p.normal[:] for p in me.polygons]), axis=1)
        axes = np.repeat(axes, [p.loop_total for p in me.polygons])
        uv0 = np.take_along_axis(np.array(V, np.float32)[ix], (axes[:,None]+[1,2])%3, axis=1)
    me.uv_layers.new(name='UVMap').data.foreach_set('uv', uv0.ravel()); C_ = np.array(C_); K = np.array(K, np.float32)
    if opt('--game'): C_ = C_ ** (1 / 2.2)
    else: C_ = C_ / .72
    me.color_attributes.new('Col', 'FLOAT_COLOR', 'CORNER').data.foreach_set('color', np.c_[C_, np.ones(len(C_))].astype(np.float32)[ix].ravel())
    me.uv_layers.new(name='RM').data.foreach_set('uv', np.c_[K[:, 0], 1 - K[:, 1]][ix].ravel()); me.uv_layers.new(name='Kind').data.foreach_set('uv', np.c_[K[:, 2], np.ones(len(K), np.float32)][ix].ravel())
    if opt('--game'):
        [me.materials.append(m) for m in SLOT]; me.polygons.foreach_set('material_index', [1 if s == 'logo' else 0 for s in S])
        if 'logo' not in names: me.materials.pop(index=1)
    else: [me.materials.append(MATS[k][0]) for k in names]; me.polygons.foreach_set('material_index', [names.index(s) for s in S])
    o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o); print('PIECE', name, lod, sum(len(p.vertices) - 2 for p in me.polygons), 'triangles', [round(c, 3) for c in o.dimensions]); return o
if opt('--game'):
    SLOT = [bpy.data.materials.new(n) for n in ('M_BS_Garden' if opt('--set') == 'garden' else 'M_BS_Furniture', 'M_BS_Badge')]
    for name in PIECES:
        for lod in range(3 if name.startswith('Digit') else 4):
            o = make(name, lod); bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active = o
            bpy.ops.export_scene.fbx(filepath=os.path.join(opt('--game'), f'{name}_{lod}.fbx'), use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE' if opt('--set') == 'boats' else 'OFF', use_triangles=True, colors_type='LINEAR', add_leaf_bones=False, bake_anim=False); bpy.data.objects.remove(o)
    print('GAME done'); sys.exit(0)

# ---------------------------------------------------------------- pictures
O = {n: make(n) for n in PIECES}; sc = bpy.context.scene
if 'Digit0' not in O: O.update({f'Digit{d}': make(f'Digit{d}') for d in range(10) if any(str(d) in str(q[0]) for q in NUMBERS) and not PIECES.update({f'Digit{d}': (lambda d=d: digit(d))})})
for n, o in O.items():
    if n in PLACES: o.location = PLACES[n]
    else: o.hide_render = o.hide_viewport = True
def copy(n, loc, turn=0, size=1): o = O[n].copy(); o.hide_render = o.hide_viewport = False; bpy.context.collection.objects.link(o); o.location = loc; o.rotation_euler.z = turn; o.scale = size if hasattr(size, '__len__') else (size,) * 3; return o
for c_ in COPIES: copy(*c_)
for v, turn, x, y, z, size in NUMBERS:
    for i, ch in enumerate(str(v)): k = (i - (len(str(v)) - 1) / 2) * size * .76; copy('Digit' + ch, (x + (.030 if not x else 0) - k * math.sin(turn), y + k * math.cos(turn), z), turn, (.10, size, size))
w = bpy.data.worlds.new('sky'); sc.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(n for n in nt.nodes if n.type == 'BACKGROUND'); sky = nt.nodes.new('ShaderNodeTexSky'); sky.sun_elevation = math.radians(40); sky.sun_rotation = math.radians(55); sky.sun_intensity = .5
nt.links.new(sky.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .2; gm = bpy.data.materials.new('turf'); gm.use_nodes = True; nt = gm.node_tree; b = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'); b.inputs['Roughness'].default_value = .95
ns = nt.nodes.new('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 90; ns.inputs['Detail'].default_value = 8; rp = nt.nodes.new('ShaderNodeValToRGB'); rp.color_ramp.elements[0].color = (.018, .035, .008, 1); rp.color_ramp.elements[1].color = (.075, .125, .025, 1)
tc = nt.nodes.new('ShaderNodeTexCoord'); nt.links.new(tc.outputs['Object'], ns.inputs['Vector']); nt.links.new(ns.outputs[0], rp.inputs[0]); nt.links.new(rp.outputs[0], b.inputs['Base Color'])
gme = bpy.data.meshes.new('ground'); gme.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)]); gme.materials.append(gm); bpy.context.collection.objects.link(bpy.data.objects.new('ground', gme))
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); bpy.context.collection.objects.link(cam); sc.camera = cam
sc.render.engine = 'CYCLES'; sc.cycles.samples = 64; sc.cycles.use_denoising = True; sc.render.resolution_x, sc.render.resolution_y = 1280, 800; sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
def look(v): p, t, f = VIEWS[v]; cam.location = p; cam.data.lens = f; cam.rotation_euler = (Vector(t) - Vector(p)).to_track_quat('-Z', 'Y').to_euler()
if opt('--set') == 'boats':
    # The preview pond. The game already has its own water.
    rp.color_ramp.elements[0].color = (.008, .047, .074, 1)
    rp.color_ramp.elements[1].color = (.024, .14, .16, 1)
    b.inputs['Roughness'].default_value = .20
    ns.inputs['Scale'].default_value = 24
    bump = nt.nodes.new('ShaderNodeBump')
    bump.inputs['Distance'].default_value = .0028
    nt.links.new(ns.outputs[0], bump.inputs['Height'])
    nt.links.new(bump.outputs[0], b.inputs['Normal'])
    sc.render.resolution_x, sc.render.resolution_y = 2100, 760
    sc.cycles.samples = 24
    gm.diffuse_color = (.024, .14, .16, 1)
    for o in O.values():
        for m in o.data.materials:
            m.diffuse_color = (*MATS[m.name][2], 1)
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            view = area.spaces.active
            view.shading.color_type = 'MATERIAL'
            view.overlay.show_overlays = False
            view.region_3d.view_perspective = 'CAMERA'
            view.region_3d.view_camera_zoom = 14
look(next(iter(VIEWS)))
if opt('--save'): bpy.ops.wm.save_as_mainfile(filepath=opt('--save'), compress=True)
if opt('--shots'):
    pf = bpy.context.preferences.addons['cycles'].preferences; pf.compute_device_type = 'OPTIX'; pf.refresh_devices()
    for d in pf.devices: d.use = d.type == 'OPTIX'
    sc.cycles.device = 'GPU'
    for v in opt('--shots').split(','): look(v); sc.render.filepath = os.path.join(WORK, f'{v}.png'); bpy.ops.render.render(write_still=True)
