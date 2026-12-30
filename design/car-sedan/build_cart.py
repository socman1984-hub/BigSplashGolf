# The Big Splash golf cart: build_car.py's tools, exporter and pictures round a cart's own shape. Same options:
# blender --background --factory-startup --python build_cart.py -- <work folder> [--shots a,b] [--save f] [--drive] [--game <folder> --lod 0..4]
# Front faces -Y, metres, wheels on z = 0; the driver sits at +x.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.argv += ['--body', 'golfcart']
SRC = open(os.path.join(HERE, 'build_car.py'), encoding='utf8').read()
def run(a, b=None):
    i = SRC.index('# ---------------------------------------------------------------- ' + a) if a else 0
    j = SRC.index('# ---------------------------------------------------------------- ' + b) if b else len(SRC)
    exec(compile('\n' * SRC[:i].count('\n') + SRC[i:j], os.path.join(HERE, 'build_car.py'), 'exec'), globals())
def borrow(name):
    i = SRC.index('\ndef %s(' % name) + 1; j = i + SRC[i:].index('\n') + 1
    while SRC[j] in ' \n': j = SRC.index('\n', j) + 1
    exec(SRC[i:j], globals())
run(None, "the shell's cage")
borrow('badge'); borrow('letters'); borrow('pod')

# ---------------------------------------------------------------- tools
def hull(secs, n=56, levels=26, ef=3.2, eb=5.):
    """a closed shape from level slices (z, front y, back y, half width), each a rounded box seen from above"""
    if LOD >= 2: n, levels = 28, 12
    S = np.array(secs, float); t = np.r_[0, np.cumsum(np.linalg.norm(np.diff(S, axis=0), axis=1))]; g = np.gradient(S, t, axis=0); bm = bmesh.new(); R = []
    for u in np.unique(np.r_[np.linspace(0, t[-1], levels), t]):
        i = min(np.searchsorted(t, u, 'right') - 1, len(t) - 2); h = t[i + 1] - t[i]; s = (u - t[i]) / h
        z, y0, y1, w = (2 * s ** 3 - 3 * s ** 2 + 1) * S[i] + (s ** 3 - 2 * s ** 2 + s) * h * g[i] + (3 * s ** 2 - 2 * s ** 3) * S[i + 1] + (s ** 3 - s ** 2) * h * g[i + 1]
        r = []
        for a in np.linspace(0, 2 * math.pi, n, endpoint=False) + math.pi / n:
            c_, s_ = math.cos(a), math.sin(a); e = 2 / (ef if s_ < 0 else eb); q = lambda v: math.copysign(abs(v) ** e, v)
            r.append(bm.verts.new((w * q(c_), (y0 + y1) / 2 + (y1 - y0) / 2 * q(s_), z)))
        R.append(r)
    for p, q in zip(R, R[1:]):
        for k in range(n): bm.faces.new((p[k], p[(k + 1) % n], q[(k + 1) % n], q[k]))
    bm.faces.new(R[0]); bm.faces.new(R[-1]); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); return bm
def carve(bm, cutters):
    def ob(b, n):
        me = bpy.data.meshes.new(n); b.to_mesh(me); b.free(); o = bpy.data.objects.new(n, me); bpy.context.collection.objects.link(o); return o
    o = ob(bm, 'whole'); cs = [ob(c_, 'cut') for c_ in cutters]
    for c_ in cs: m = o.modifiers.new('b', 'BOOLEAN'); m.object = c_; m.operation = 'DIFFERENCE'; m.solver = 'EXACT'
    out = bmesh.new(); out.from_mesh(o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh())
    for q in [o] + cs: bpy.data.objects.remove(q)
    return out
def drum(x0, x1, y, z, r, seg=56):
    bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=abs(x1 - x0))
    bm.transform(Matrix.Translation(((x0 + x1) / 2, y, z)) @ Matrix.Rotation(math.pi / 2, 4, 'Y')); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); return bm
def block(x0, x1, y0, y1, z0, z1, r=0):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts: v.co = ((x0 + x1) / 2 + v.co.x * (x1 - x0), (y0 + y1) / 2 + v.co.y * (y1 - y0), (z0 + z1) / 2 + v.co.z * (z1 - z0))
    if r: bmesh.ops.bevel(bm, geom=bm.edges[:], offset=r, segments=4, profile=.5, affect='EDGES')
    return bm
def add_by(bm, of, levels=(), smooth=38.):
    """into the parts, each face in the material `of` says, split clean at some heights"""
    for z in levels: bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, z), plane_no=(0, 0, 1))
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4]); bm.normal_update(); lim = math.cos(math.radians(smooth)); P = {}
    for f in bm.faces:
        k = of(f.calc_center_median(), f.normal); V_, N_, F_ = P.setdefault(k, ([], [], [])); ids = []
        for v in f.verts:
            n = sum((g.normal * g.calc_area() for g in v.link_faces if g.normal.dot(f.normal) >= lim), Vector()); ids.append(len(V_)); V_.append(v.co[:]); N_.append((n.normalized() if n.length > 1e-12 else f.normal)[:])
        F_.append(ids)
    for k, q in P.items(): add(k, *q)
    bm.free()
def tree(bm): bm.normal_update(); return BVHTree.FromBMesh(bm)
def ray(t, o, d): p, n, _, _ = t.ray_cast(Vector(o), Vector(d).normalized()); return p, n
def bend(P, k=6):
    """a smooth line through some points"""
    P = np.array(P, float); Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); out = []
    for i in range(1, len(Q) - 2):
        for s in np.linspace(0, 1, k, endpoint=False): out.append(tuple(.5 * (2 * Q[i] + (Q[i + 1] - Q[i - 1]) * s + (2 * Q[i - 1] - 5 * Q[i] + 4 * Q[i + 1] - Q[i + 2]) * s * s + (3 * Q[i] - Q[i - 1] - 3 * Q[i + 1] + Q[i + 2]) * s ** 3)))
    return out + [tuple(P[-1])]

# ---------------------------------------------------------------- body
RA, ZA, IN = .285, .235, .27                                     # the arches, and how far in they go
arch = lambda ax: [drum(s * IN, s * .9, ax, ZA, RA) for s in (1, -1)]
def in_arch(c_, n, ax):
    y, z = c_.y - ax, c_.z - ZA; d = math.hypot(y, z)
    return abs(d - RA) < .004 and (y * n.y + z * n.z) / d < -.7 or d < RA and abs(abs(c_.x) - IN) < .003 and abs(n.x) > .9
def lamp_at(t, o, d, size): p, n = ray(t, o, d); return Matrix.Translation(p) @ n.to_track_quat('X', 'Z').to_matrix().to_4x4() @ Matrix.Diagonal((1, *size, 1))
def sockets(t, o, d, size):
    out = []
    for s in (1, -1): b = drum(-.04, .10, 0, 0, 1.03, 40); b.transform(lamp_at(t, (o[0] * s, *o[1:]), d, size)); bmesh.ops.recalc_face_normals(b, faces=b.faces); out.append(b)
    return out
HEAD = ((.405, -3, .600), (0, 1, 0), (.092, .046)); STOP = ((.500, 4, .515), (0, -1, 0), (.046, .062))
COWL = [(.225, -1.12, -.50, .50), (.27, -1.19, -.47, .565), (.36, -1.225, -.455, .592), (.47, -1.215, -.45, .600), (.57, -1.165, -.45, .596), (.67, -1.075, -.452, .580), (.76, -.965, -.456, .556), (.83, -.865, -.465, .525), (.875, -.780, -.485, .480), (.892, -.715, -.52, .41)]
cowl = hull(COWL); CT = tree(cowl)
cowl = carve(cowl, arch(AXF) + [block(-.46, .46, -.60, -.3, .30, .70, .03)] + sockets(CT, *HEAD))      # and room for the feet
add_by(cowl, lambda c_, n: 'black' if in_arch(c_, n, AXF) or c_.z < .315 or c_.y > -.605 and abs(c_.x) < .465 and c_.z < .705 and (n.y > .5 or c_.y > -.55 and abs(n.y) < .3) and not (n.y > .9 and c_.y > -.47) else 'paint', (.315,))
TAILB = [(.235, .21, 1.06, .50), (.27, .175, 1.11, .565), (.36, .160, 1.135, .594), (.47, .165, 1.130, .600), (.55, .185, 1.105, .592), (.61, .215, 1.065, .570), (.645, .255, 1.015, .530), (.655, .30, .97, .47)]
back_ = hull(TAILB, ef=5, eb=4); BT = tree(back_)
back_ = carve(back_, arch(AXR) + [block(-.405, .405, .77, 1.6, .405, .9, .02)] + sockets(BT, *STOP))      # the well the bags stand in
add_by(back_, lambda c_, n: 'black' if in_arch(c_, n, AXR) or c_.z < .325 or abs(c_.x) < .407 and c_.y > .768 and c_.z > .403 and (abs(c_.x) > .38 and abs(n.x) > .5 or c_.y < .795 or c_.z < .43 and n.z > .3) else 'paint', (.325,))
rbox('black', (.50, 2.10, .07), (0, .0, .235), r=.01)                       # the frame
rbox('black', (1.06, .78, .05), (0, -.14, .275), r=.01)                     # the floor, its ribs and sills
for x in np.linspace(-.42, .42, 13): rbox('trim', (.018, .56, .010), (x, -.14, .303), r=.003, seg=1)
rbox('paint', (.055, .80, .085), (.560, -.14, .285), r=.022, seg=3, mirror=True)
rbox('black', (.90, .03, .26), (0, -.545, .385), (.55, 0, 0), r=.01)         # the toe board, pedals on it
for x, w, z in ((.22, .055, .42), (.34, .09, .42)): rbox('steel', (w, .012, .11), (x, -.500, z), (.55, 0, 0), r=.004)

# ---------------------------------------------------------------- dash and wheel
rbox('gloss', (1.02, .10, .17), (0, -.452, .775), (-.12, 0, 0), r=.03, seg=3)
rbox('gap', (.30, .02, .095), (-.30, -.402, .775), (-.12, 0, 0), r=.01); rbox('gap', (.17, .02, .06), (.36, -.402, .80), (-.12, 0, 0), r=.01)
for x in (-.06, .065): lathe('trim', [(.030, -.02), (.044, .0), (.047, .035), (.043, .036), (.038, -.005), (0, -.006)], Matrix.Translation((x, -.380, .765)) @ Matrix.Rotation(-math.pi / 2, 4, 'Y'), 20)
M = Matrix.Translation((.27, -.235, .945)) @ Matrix.Rotation(math.radians(-38), 4, 'X') @ Matrix.Rotation(math.pi / 2, 4, 'Z')
lathe('black', [(.165 + .0145 * math.cos(a), .0145 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 9)], M, 40, 80)
lathe('black', [(.055, -.04), (.052, .0), (.03, .012), (0, .013)], M, 20)
for a in (0, 2 * math.pi / 3, -2 * math.pi / 3): rbox('rimdark', (.014, .036, .118), M @ Matrix.Rotation(a, 4, 'X') @ Vector((-.004, 0, .102)), (M @ Matrix.Rotation(a, 4, 'X')).to_euler(), .005)
tube('black', [M @ Vector((-.02, 0, 0)), (.27, -.43, .70)], .026, 10)
rbox('canopy', (.085, .125, .004), M @ Vector((.020, 0, 0)), (M @ Matrix.Rotation(math.pi / 2, 4, 'Y') @ Matrix.Rotation(math.pi / 2, 4, 'Z')).to_euler(), r=0)      # a scorecard on the clip

# ---------------------------------------------------------------- seats
rbox('black', (1.00, .54, .05), (0, .47, .660), r=.015)
for x in (.268,): rbox('seat', (.525, .50, .125), (x, .455, .735), (.05, 0, 0), .05, 4, True, (.96, .94)); rbox('seat', (.525, .105, .37), (x, .770, 1.015), (-.17, 0, 0), .045, 4, True, (.94, .9))
rbox('black', (1.03, .022, .34), (0, .832, 1.012), (-.17, 0, 0), r=.008)
tube('black', bend([(.545, .74, .70), (.585, .70, .84), (.585, .58, .90), (.585, .36, .90), (.575, .27, .84), (.545, .26, .70)]), .015, 10, True)

# ---------------------------------------------------------------- roof, posts, windscreen
FP = [(.500, -.655, .845), (.512, -.560, 1.25), (.515, -.440, 1.775)]; RP = [(.478, .905, .62), (.500, .885, 1.10), (.510, .800, 1.775)]
for P in (FP, RP): tube('black', bend(P), .0175, 12, True)
roof = [(1.752, -.665, 1.075, .555), (1.760, -.700, 1.115, .590), (1.785, -.712, 1.128, .604), (1.808, -.690, 1.105, .588), (1.828, -.610, 1.02, .52), (1.838, -.43, .84, .37), (1.841, -.10, .50, .14)]
add_by(hull(roof, 64, 22, 5, 5), lambda c_, n: 'trim' if n.z < -.85 and LOD < 2 else 'canopy', smooth=50)
rbox('black', (1.00, .03, .025), (0, -.448, 1.745), r=.006); rbox('black', (1.00, .03, .025), (0, .805, 1.745), r=.006)
A0, A1 = Vector((0, -.668, .872)), Vector((0, -.468, 1.738)); lean = math.atan2(A1.y - A0.y, A1.z - A0.z); LEN = (A1 - A0).length
rbox('lens', (.965, .006, LEN), (A0 + A1) / 2, (-lean, 0, 0), r=0)
for t in (0, .52, 1.): p = A0.lerp(A1, t); rbox('gloss', (.975, .014, .016 if t != .52 else .022), p, (-lean, 0, 0), r=.004)
for x in (.482,): rbox('gloss', (.013, .014, LEN), Vector((x, 0, 0)) + (A0 + A1) / 2, (-lean, 0, 0), r=.003, mirror=True)

# ---------------------------------------------------------------- lamps and badges
def lamp(t, o, d, size, inner, dome, seg=36):
    M = lamp_at(t, o, d, size)
    lathe('gloss', [(1.10, -.03), (1.10, .004), (1.02, .010), (.96, .007)], M, seg, mirror=True); lathe('housing', [(.97, .006), (.90, -.018), (0, -.022)], M, seg, mirror=True)
    lathe(inner, [(.62, -.021), (.55, -.010), (.30, -.004), (0, -.003)], M, seg, mirror=True); lathe(dome, [(.98, .006), (.80, .013), (.45, .018), (0, .020)], M, seg, mirror=True)
lamp(CT, *HEAD, 'led', 'lens'); lamp(BT, *STOP, 'redled', 'redlens')
p, n = ray(CT, (0, -3, .600), (0, 1, 0)); badge(p, -1, .062, math.atan2(n.z, -n.y))
for z in (.405, .440, .475): tube('gloss', [Vector((x, ray(CT, (x, -3, z), (0, 1, 0))[0].y - .002, z)) for x in np.linspace(-.23, .23, 13)], .009, 6, flat=.8)      # vents
rear = lambda x, z: ray(BT, (x, 4, z), (0, -1, 0))
if LOD < 2: letters('BIG SPLASH', .366, .036, 1.35)
tube('black', [Vector((x, ray(BT, (min(abs(x), .5), 4, .275), (0, -1, 0))[0].y + .018 + .004, .275)) for x in np.linspace(-.465, .465, 17)], .034, 10, flat=.9)      # bumpers
tube('black', [Vector((x, ray(CT, (min(abs(x), .5), -3, .275), (0, 1, 0))[0].y - .014 - .004, .275)) for x in np.linspace(-.465, .465, 17)], .032, 10, flat=.9)

# ---------------------------------------------------------------- bags
tube('black', bend([(-.40, .90, .98), (-.38, 1.02, 1.00), (0, 1.03, 1.00), (.38, 1.02, 1.00), (.40, .90, .98)]), .012, 8)
def bag(x, main, trim_, seed):
    rnd = np.random.RandomState(seed); B_ = Matrix.Translation((x, .965, .412)) @ Matrix.Rotation(math.radians(-7), 4, 'X'); up = B_ @ Matrix.Rotation(-math.pi / 2, 4, 'Y')
    lathe('black', [(0, 0), (.118, 0), (.124, .02), (.122, .05)], up, 28); lathe(main, [(.120, .05), (.116, .30), (.118, .60), (.124, .74)], up, 28)
    lathe(trim_, [(.124, .74), (.133, .755), (.135, .80), (.130, .825), (.118, .826), (.112, .79)], up, 28); lathe('gap', [(0, .797), (.116, .795), (.116, .77), (0, .77)], up, 28)
    rbox(main, (.165, .070, .30), B_ @ Vector((0, .118, .25)), B_.to_euler(), .028, 3); rbox(main, (.150, .055, .17), B_ @ Vector((0, .115, .53)), B_.to_euler(), .024, 3)
    rbox(main, (.055, .150, .36), B_ @ Vector((math.copysign(.118, x), .02, .30)), B_.to_euler(), .022, 3)
    p = B_ @ Vector((0, .1445, .53)); badge(p, 1, .036, 0) if LOD < 3 else None
    tube('trim', [B_ @ Vector((-.125, 0, .62)), B_ @ Vector((-.13, .10, .635)), B_ @ Vector((0, .152, .64)), B_ @ Vector((.13, .10, .635)), B_ @ Vector((.125, 0, .62))], .010, 6)
    for k in range(9):                                             # nine irons and a putter's worth; three woods in covers
        gx, gy = (k % 3 - 1) * .062, (k // 3 - 1) * .060; hd = .93 + .035 * (k // 3 == 0) + rnd.uniform(0, .045) + (.02 if k < 3 else 0); l_ = Vector((gx * 1.15 + rnd.uniform(-.01, .01), gy * 1.1, hd))
        tube('chrome', [B_ @ Vector((gx, gy, .78)), B_ @ l_], .0052 if LOD < 2 else .009, 6)
        if k < 3: pod(['black', trim_, main][k], B_ @ (l_ + Vector((0, .010, .005))), (.036, .047, .088), (.22, 0, rnd.uniform(-.5, .5)), mirror=False, seg=(16, 10), e=.9)
        else: rbox('chrome', (.013, .078, .046), B_ @ (l_ + Vector((0, .026, .010))), (.45, 0, rnd.uniform(-.7, .7)), .005, 2, taper=(.6, .8))
bag(.190, 'bag', 'canopy', 3); bag(-.190, 'canopy', 'black', 8)

# ---------------------------------------------------------------- wheels
def wheel(ax):
    M = Matrix.Translation((B.HX, ax, WR)); w = .104
    PIECE[0] = 'Wheel' if ax < 0 else 'spare'
    half = [(.128, .086), (.134, .096), (.150, .102), (.180, w), (.205, .100), (.221, .088), (.229, .070)]; g = []
    for x in (.045, .015): g += [(.230, x + .005), (.2245, x + .004), (.2245, x - .004), (.230, x - .005)]
    lathe('tyre', half + g + [(r, -x) for r, x in (half + g)[::-1]], M, 48, 32, True)
    lathe('rim', [(.128, -.088), (.122, -.080), (.112, -.06), (.110, .045), (.118, .070), (.124, .084), (.131, .090), (.134, .088)], M, 48, 40, True)
    lathe('gap', [(.112, .012), (0, .012)], M, 36, 30, True)
    for k in range(7):
        a = 2 * math.pi * k / 7 + math.pi / 2; R_ = M @ Matrix.Rotation(a, 4, 'X'); rbox('rim', (.018, .030, .088), R_ @ Vector((.056, 0, .072)), (R_ @ Matrix.Rotation(-.12, 4, 'Y')).to_euler(), .006, 2, True, (1, 1.25))
        lathe('steel', [(.0055, .066), (.0055, .076), (0, .078)], R_ @ Matrix.Rotation(math.pi / 7, 4, 'X') @ Matrix.Translation((0, 0, .030)), 6, 20, True)
    lathe('rim', [(.044, .040), (.043, .066), (.024, .070)], M, 28, 40, True); lathe('gloss', [(.024, .070), (.021, .078), (0, .080)], M, 24, 30, True)
    PIECE[0] = 'HubF' if ax < 0 else 'HubR'; lathe('caliper', [(.095, -.05), (.098, .008), (0, .009)], M, 24, 30, True); lathe('caliper', [(.030, -.20), (.030, -.05)], M, 12, 30, True); PIECE[0] = 'Body'
wheel(AXF); wheel(AXR)

ROWS = [(0, 0)] * 12
run('objects')
