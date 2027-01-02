# Majestic Springs' 19th hole: the open pavilion by the pond, its boulder sign, flag and trash can,
# as models for a Big Splash Golf mod. Run with Blender, no window needed:
#   blender --background --factory-startup --python build_19th_hole.py -- <mod folder> <folder for the .blend and pictures>
#
# Measured from the course's aerial photo and two photos taken there (28 Dec 2026).
# Space: X west and Y south of the slab's north-east corner, Z up, metres. So the front (Blender's -Y,
# glTF's +Z) is the pond side, north.

import bpy, math, os, random, sys
import numpy as np
from mathutils import Vector, noise

MOD, WORK = sys.argv[sys.argv.index('--') + 1:][:2]
W, D = 23.9, 20.0                       # the slab and eaves: along the pond, and back from it
GE, GW, GN, GS = 5.2, 19.9, 6.0, 18.0   # the raised middle: its east, west, north and south walls
CORE = 10.0                             # the serving room's east wall (the patio is open up to it)
SLAB, EAVE, SKIRT, WALL, RIDGE = 0.12, 2.92, 4.08, 4.4, 7.3
random.seed(19)
rng = np.random.default_rng(19)
os.makedirs(os.path.join(WORK, 'textures'), exist_ok=True)
for o in list(bpy.data.objects): bpy.data.objects.remove(o)

# ---------------------------------------------------------------- pictures

def fbm(h, w, fy, fx, octaves=5):
    """Tiling noise, 0 to 1"""
    out, amp = np.zeros((h, w)), 1.0
    for _ in range(octaves):
        g = rng.random((fy, fx))
        y, x = np.arange(h) / h * fy, np.arange(w) / w * fx
        yi, xi = y.astype(int), x.astype(int)
        ty, tx = y - yi, x - xi
        ty, tx = (ty * ty * (3 - 2 * ty))[:, None], (tx * tx * (3 - 2 * tx))[None, :]
        a, b = g[yi][:, xi], g[yi][:, (xi + 1) % fx]
        c, d = g[(yi + 1) % fy][:, xi], g[(yi + 1) % fy][:, (xi + 1) % fx]
        out += amp * ((a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty)
        amp *= 0.5; fy = min(fy * 2, h); fx = min(fx * 2, w)
    return (out - out.min()) / (out.max() - out.min())

def mix(a, b, t): return np.asarray(a)[None, None] * (1 - t[..., None]) + np.asarray(b)[None, None] * t[..., None]

def picture(name, rgb):
    h, w = rgb.shape[:2]
    img = bpy.data.images.new(name, w, h, alpha=False)
    px = np.ones((h, w, 4), np.float32); px[..., :3] = np.clip(rgb, 0, 1)
    img.pixels.foreach_set(px[::-1].ravel())     # (row 0 is the top here)
    img.filepath_raw = os.path.join(WORK, 'textures', name + '.png'); img.file_format = 'PNG'
    img.save(); img.pack()
    return img

def wood(a, b, size=512):                        # grain along v
    n, f = fbm(size, size, 2, 48), fbm(size, size, 4, 6)
    return mix(a, b, np.clip(n * 0.7 + f * 0.3, 0, 1))

def boards(rgb, count, dark=0.45):               # upright grooves
    w = rgb.shape[1]; x = (np.arange(w) / w * count) % 1
    g = np.where(np.minimum(x, 1 - x) < 0.045, dark, 1.0)
    tone = 0.93 + 0.14 * rng.random(count)[(np.arange(w) * count // w)]
    return rgb * (g * tone)[None, :, None]

P = {}
P['post'] = picture('post', wood((.50, .31, .17), (.74, .50, .29)))
P['beam'] = picture('beam', wood((.27, .14, .07), (.44, .25, .13)))
P['siding'] = picture('siding', boards(wood((.55, .34, .17), (.74, .50, .28), 1024), 8))
P['ceiling'] = picture('ceiling', boards(wood((.62, .42, .22), (.80, .60, .36)), 8, .6))
P['cream'] = picture('cream', boards(mix((.86, .70, .52), (.93, .79, .62), fbm(512, 512, 6, 6)), 8, .72))
n = fbm(1024, 1024, 5, 5, 7)
slab = mix((.47, .44, .40), (.64, .61, .56), n)
for k in (0,):                                   # (a joint cut every 2.5 m: the picture's edge)
    slab[:4, :] *= .6; slab[:, :4] *= .6
P['concrete'] = picture('concrete', slab)
P['roof'] = picture('roof', mix((.13, .20, .16), (.18, .27, .21), fbm(512, 512, 3, 3)))
P['fascia'] = picture('fascia', mix((.15, .20, .15), (.22, .29, .22), fbm(256, 512, 2, 5)))
P['barnwood'] = picture('barnwood', boards(wood((.30, .25, .20), (.52, .45, .37)), 4))
P['barrel'] = picture('barrel', boards(wood((.30, .18, .10), (.50, .33, .20)), 12))
n, m, s = fbm(1024, 1024, 5, 4, 8), fbm(1024, 1024, 7, 7, 6), fbm(1024, 1024, 12, 3, 6)
rock = mix((.34, .29, .23), (.70, .62, .50), np.clip(n * .5 + s * .6 - .05, 0, 1))
rust, dark = np.clip((m - .52) * 2.5, 0, 1) * .45, np.clip((fbm(1024, 1024, 9, 6, 7) - .60) * 3, 0, 1) * .45
rock = rock * (1 - rust)[..., None] + np.array((.56, .39, .20)) * rust[..., None]
rock *= (1 - dark)[..., None] * (.82 + .36 * fbm(1024, 1024, 60, 40, 4))[..., None]
P['rock'] = picture('rock', rock * .72)
P['can'] = picture('can', mix((.42, .38, .27), (.51, .46, .34), fbm(256, 256, 4, 4)) + (.35 * (fbm(256, 256, 24, 24, 3) > .83))[..., None])

# The flag of the United States, to its own proportions
fh, fw = 520, 988
f = np.zeros((fh, fw, 3))
f[:] = (.94, .93, .91)
for k in range(0, 13, 2): f[k * 40:(k + 1) * 40] = (.63, .05, .10)
uh, uw = 280, 395
f[:uh, :uw] = (.05, .08, .26)
yy, xx = np.mgrid[0:fh, 0:fw]
def star(cx, cy, r):
    dx, dy = xx - cx, cy - yy
    a = (np.arctan2(dx, dy) + math.pi / 5) % (2 * math.pi / 5) - math.pi / 5
    q = np.hypot(dx, dy); px, py = q * np.cos(a), np.abs(q * np.sin(a))
    ax, ay = r * .382 * math.cos(math.pi / 5), r * .382 * math.sin(math.pi / 5)
    f[(px * ay + py * (r - ax)) <= r * ay] = (.96, .96, .95)
for row in range(9):
    for c in range(6 if row % 2 == 0 else 5): star(uw / 12 * (2 * c + 1 + row % 2), uh / 10 * (row + 1), 16)
P['flag'] = picture('flag', f)

# The oval sign on the pond side: a golf cart (its lettering can't be read in the photos, so it has none)
sh, sw = 700, 512
g = wood((.74, .67, .56), (.86, .80, .70), 700)[:, :512].copy()
yy, xx = np.mgrid[0:sh, 0:sw]
def line(x0, y0, x1, y1, t=5, c=(.16, .13, .11)):
    L = max(math.hypot(x1 - x0, y1 - y0), 1); u = np.clip(((xx - x0) * (x1 - x0) + (yy - y0) * (y1 - y0)) / L ** 2, 0, 1)
    g[np.hypot(xx - x0 - u * (x1 - x0), yy - y0 - u * (y1 - y0)) < t] = c
def poly(pts, close=True):
    for a, b in zip(pts, pts[1:] + (pts[:1] if close else [])): line(*a, *b)
for y in (205, 415, 505, 545, 585, 625): line(0, y, sw, y, 2.5, (.42, .35, .28))
poly([(175, 90), (325, 90), (330, 105), (170, 105)])
line(185, 105, 140, 250); line(310, 105, 300, 250)
poly([(140, 250), (105, 300), (85, 370), (400, 370), (400, 290), (300, 275), (285, 310), (215, 310), (205, 255)])
line(215, 310, 215, 340); line(205, 255, 235, 215)
for cx in (145, 330):
    r = np.hypot(xx - cx, yy - 375); g[r < 48] = (.12, .10, .09); g[r < 23] = (.86, .82, .74)
e = np.hypot((xx - sw / 2) / (sw / 2), (yy - sh / 2) / (sh / 2)); g[e > .95] = (.20, .12, .07)
P['cart'] = picture('cart', g)

# ---------------------------------------------------------------- materials

def material(name, pic=None, colour=(1, 1, 1), rough=.8, metal=0, glow=None, alpha=1):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*colour, 1)
    b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    if pic:
        t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = P[pic]
        m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    if glow:
        b.inputs['Emission Color'].default_value = (*glow, 1); b.inputs['Emission Strength'].default_value = 1
    if alpha < 1: b.inputs['Alpha'].default_value = alpha; m.surface_render_method = 'BLENDED'
    m.use_backface_culling = True
    return m

M = {k: material(k, k, rough=r, metal=q) for k, r, q in (
    ('post', .8, 0), ('beam', .8, 0), ('siding', .85, 0), ('ceiling', .7, 0), ('cream', .75, 0), ('concrete', .9, 0),
    ('roof', .7, 0), ('fascia', .6, 0), ('barnwood', .9, 0), ('barrel', .7, 0), ('rock', .95, 0), ('can', .8, 0), ('flag', .8, 0), ('cart', .7, 0))}
M['iron'] = material('iron', colour=(.018, .016, .015), rough=.5)
M['red'] = material('red', colour=(.42, .02, .025), rough=.85)
M['table'] = material('table', colour=(.055, .035, .025), rough=.45)
M['trim'] = material('trim', colour=(.10, .035, .015), rough=.7)
M['black'] = material('black', colour=(.012, .014, .014), rough=.35)
M['white'] = material('white', colour=(.70, .62, .52), rough=.6)
M['glass'] = material('glass', colour=(.03, .04, .045), rough=.08)
M['steel'] = material('steel', colour=(.30, .30, .30), rough=.4, metal=.8)
M['bulb'] = material('bulb', colour=(1, .62, .25), rough=.4, glow=(1, .50, .14))
M['green'] = material('green', colour=(.022, .055, .036), rough=.55)
M['pennant'] = material('pennant', colour=(.16, .012, .025), rough=.6)

# ---------------------------------------------------------------- shapes

class Model:
    """Faces by material, with a picture repeating every `tile` metres (v up the grain)"""
    def __init__(self, name): self.name, self.parts = name, {}
    def face(self, mat, pts, uv=None, smooth=None):
        self.parts.setdefault(mat, []).append(([Vector(p) for p in pts], uv, smooth))
    def flat(self, mat, pts, tile=1, up=None):
        """uv from where it is: u across, v along `up`"""
        pts = [Vector(p) for p in pts]
        nrm = (pts[1] - pts[0]).cross(pts[2] - pts[0]).normalized()
        if up is None: up = Vector((0, 1, 0)) if abs(nrm.z) > .9 else Vector((0, 0, 1))
        up = Vector(up); v = (up - nrm * up.dot(nrm)).normalized(); u = v.cross(nrm)
        self.face(mat, pts, [(p.dot(u) / tile, p.dot(v) / tile) for p in pts])
    def box(self, mat, lo, hi, tile=1, up=None, skip=''):
        (a, b, c), (d, e, g) = lo, hi
        q = {'n': [(d, b, c), (a, b, c), (a, b, g), (d, b, g)][::-1] , 's': [(a, e, c), (d, e, c), (d, e, g), (a, e, g)][::-1],
             'e': [(a, b, c), (a, e, c), (a, e, g), (a, b, g)][::-1], 'w': [(d, e, c), (d, b, c), (d, b, g), (d, e, g)][::-1],
             't': [(a, b, g), (d, b, g), (d, e, g), (a, e, g)], 'b': [(a, e, c), (d, e, c), (d, b, c), (a, b, c)]}
        mid = Vector(((a + d) / 2, (b + e) / 2, (c + g) / 2))
        for k, pts in q.items():
            if k in skip: continue
            pts = [Vector(p) for p in pts]
            n = (pts[1] - pts[0]).cross(pts[2] - pts[0])
            if n.dot(sum(pts, Vector()) / 4 - mid) < 0: pts.reverse()
            self.flat(mat, pts, tile, up)
    def rod(self, mat, pts, r, sides=5, tile=1, caps=True):
        """A bar along a path"""
        pts = [Vector(p) for p in pts]; rings = []
        for i, p in enumerate(pts):
            t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
            a = t.cross(Vector((0, 0, 1)) if abs(t.z) < .9 else Vector((1, 0, 0))).normalized(); b = t.cross(a)
            rings.append([p + (a * math.cos(k * 2 * math.pi / sides) + b * math.sin(k * 2 * math.pi / sides)) * r for k in range(sides)])
        for A, B in zip(rings, rings[1:]):
            for k in range(sides):
                j = (k + 1) % sides
                self.face(mat, [A[k], A[j], B[j], B[k]], [(k / sides, 0), ((k + 1) / sides, 0), ((k + 1) / sides, 1), (k / sides, 1)], True)
        if caps: self.face(mat, rings[0][::-1]); self.face(mat, rings[-1])
    def lathe(self, mat, at, prof, sides=16, turn=0, smooth=True, bottom=False, uvs=1):
        """A turned shape: [(radius, height)...] from the bottom up"""
        at = Vector(at)
        ring = lambda r, z: [at + Vector((r * math.cos(turn + k * 2 * math.pi / sides), r * math.sin(turn + k * 2 * math.pi / sides), z)) for k in range(sides)]
        R = [ring(*p) for p in prof]
        for (A, pa), (B, pb) in zip(zip(R, prof), list(zip(R, prof))[1:]):
            for k in range(sides):
                j = (k + 1) % sides
                self.face(mat, [A[k], A[j], B[j], B[k]], [(uvs * k / sides, pa[1]), (uvs * (k + 1) / sides, pa[1]), (uvs * (k + 1) / sides, pb[1]), (uvs * k / sides, pb[1])], smooth)
        self.face(mat, R[-1], [(p.x - at.x, p.y - at.y) for p in R[-1]])
        if bottom: self.face(mat, R[0][::-1], [(p.x - at.x, p.y - at.y) for p in R[0][::-1]])
    def add(self, other, at, turn=0, scale=1):
        c, s = math.cos(turn), math.sin(turn)
        for mat, fs in other.parts.items():
            for pts, uv, sm in fs:
                self.parts.setdefault(mat, []).append(([Vector((at[0] + (p.x * c - p.y * s) * scale, at[1] + (p.x * s + p.y * c) * scale, at[2] + p.z * scale)) for p in pts], uv, sm))
    def make(self):
        obs = []
        for mat, fs in self.parts.items():
            vs, idx, uvs, sm, seen = [], [], [], [], {}
            for pts, uv, smooth in fs:
                f = []
                for p in pts:
                    k = (round(p.x, 5), round(p.y, 5), round(p.z, 5)) if smooth else None
                    if k is None or k not in seen:
                        vs.append(p)
                        if k is not None: seen[k] = len(vs) - 1
                        f.append(len(vs) - 1)
                    else: f.append(seen[k])
                if len(set(f)) < 3: continue
                idx.append(f); sm.append(bool(smooth)); uvs += uv or [(0, 0)] * len(pts)
            me = bpy.data.meshes.new(f'{self.name}_{mat}'); me.from_pydata(vs, [], idx)
            layer = me.uv_layers.new(name='UVMap')
            if len(uvs) == len(me.loops): layer.data.foreach_set('uv', [c for q in uvs for c in q])
            me.polygons.foreach_set('use_smooth', sm)
            me.materials.append(M[mat]); me.update()
            ob = bpy.data.objects.new(me.name, me); bpy.context.scene.collection.objects.link(ob); obs.append(ob)
        root = bpy.data.objects.new(self.name, None); bpy.context.scene.collection.objects.link(root)
        for o in obs: o.parent = root
        self.obs = obs + [root]
        return self
    def export(self, folder):
        os.makedirs(os.path.join(MOD, folder), exist_ok=True)
        bpy.ops.object.select_all(action='DESELECT')
        for o in self.obs: o.select_set(True)
        path = os.path.join(MOD, folder, self.name + '.glb')
        bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_apply=True, export_yup=True, export_image_format='AUTO', export_animations=False)
        tris = sum(len(p.vertices) - 2 for o in self.obs if o.type == 'MESH' for p in o.data.polygons)
        xs = [v.co for o in self.obs if o.type == 'MESH' for v in o.data.vertices]
        lo, hi = [min(v[i] for v in xs) for i in range(3)], [max(v[i] for v in xs) for i in range(3)]
        print(f'MADE {self.name}: {tris} triangles, {os.path.getsize(path) // 1024} KB, from {[round(v, 3) for v in lo]} to {[round(v, 3) for v in hi]}')

# ---------------------------------------------------------------- the pavilion

B = Model('pavilion')
# (its sides go down into the ground: the real floor is nearly level with the grass, so it's put up as an
# object, which has no foundation built under it; mod.json's sink sets how far it stands out)
B.box('concrete', (0, 0, -.6), (W, D, SLAB), 2.5, skip='b')

# the skirt roof: four slopes from the eaves up to the raised middle, with ribs and hips
outer = [(0, 0), (W, 0), (W, D), (0, D)]
inner = [(GE, GN), (GW, GN), (GW, GS), (GE, GS)]
top, under = EAVE, EAVE - .10
for k in range(4):
    a, b, c, d = outer[k], outer[(k + 1) % 4], inner[(k + 1) % 4], inner[k]
    A, Bb, C, Dd = (*a, top), (*b, top), (*c, SKIRT), (*d, SKIRT)
    up = Vector(((d[0] - a[0]) if k % 2 else 0, 0 if k % 2 else (d[1] - a[1]), SKIRT - top))
    B.flat('roof', [A, Bb, C, Dd], 2, up)
    low = lambda p: (p[0], p[1], p[2] - .10)
    B.flat('ceiling', [low(Dd), low(C), low(Bb), low(A)], 1.2, up)
    # ribs, each from the eave up to the wall or the hip it meets
    along = k % 2                                 # (0: the eave runs along X)
    e0, e1 = sorted((a[along], b[along])); i0, i1 = sorted((c[along], d[along]))
    across0, across1 = a[1 - along], d[1 - along]
    t = e0 + .15
    while t < e1 - .1:
        q = min(1, (t - e0) / (i0 - e0) if t < i0 else 1, (e1 - t) / (e1 - i1) if t > i1 else 1)
        if q > .04:
            def at(dt, u, dz):
                p = [0, 0, top + (SKIRT - top) * u + dz]; p[along] = t + dt; p[1 - along] = across0 + (across1 - across0) * u
                return Vector(p)
            for s0, s1 in ((-.035, 0), (0, .035)):
                z0, z1 = (0, .035) if s0 < 0 else (.035, 0)
                pts = [at(s0, 0, z0), at(s1, 0, z1), at(s1, q, z1), at(s0, q, z0)]
                if (pts[1] - pts[0]).cross(pts[2] - pts[0]).z < 0: pts.reverse()
                B.flat('roof', pts, 2, up)
        t += .30
    # the hip's cap
    B.rod('fascia', [(a[0], a[1], top + .01), (d[0], d[1], SKIRT + .01)], .07, 6)

# the eaves: green metal over a wooden beam
for lo, hi in (((-.03, -.03), (W + .03, 0)), ((-.03, D), (W + .03, D + .03)), ((-.03, 0), (0, D)), ((W, 0), (W + .03, D))):
    B.box('fascia', (*lo, EAVE - .27), (*hi, EAVE + .02), 2)
i = .12
for lo, hi in (((i, i), (W - i, i + .14)), ((i, D - i - .14), (W - i, D - i)), ((i, i + .14), (i + .14, D - i - .14)), ((W - i - .14, i + .14), (W - i, D - i - .14))):
    along = (1, 0, 0) if hi[0] - lo[0] > hi[1] - lo[1] else (0, 1, 0)
    B.box('beam', (*lo, EAVE - .46), (*hi, EAVE - .10), 1, along)

# the raised middle: gables of upright boards, the roof over them
over, hy = .4, (GS - GN) / 2
my = (GN + GS) / 2
slope = (RIDGE - WALL) / (hy + over)
wall_top = RIDGE - slope * hy
for x, sgn in ((GE, -1), (GW, 1)):
    pts = [(x, GN, SKIRT - .25), (x, GS, SKIRT - .25), (x, GS, wall_top - .05), (x, my, RIDGE - .05), (x, GN, wall_top - .05)]
    if (Vector(pts[1]) - Vector(pts[0])).cross(Vector(pts[2]) - Vector(pts[0])).x * sgn < 0: pts.reverse()
    B.flat('siding', pts, 1.6)
for y, sgn in ((GN, -1), (GS, 1)):
    pts = [(GE, y, SKIRT - .25), (GW, y, SKIRT - .25), (GW, y, wall_top), (GE, y, wall_top)]
    if sgn > 0: pts.reverse()
    B.flat('siding', pts, 1.6)
x0, x1 = GE - over, GW + over
for sgn in (-1, 1):
    ey = my + sgn * (hy + over)
    up = Vector((0, my - ey, RIDGE - WALL))
    pts = [Vector(p) for p in ((x0, ey, WALL), (x1, ey, WALL), (x1, my, RIDGE), (x0, my, RIDGE))]
    if (pts[1] - pts[0]).cross(pts[2] - pts[0]).z < 0: pts.reverse()
    B.flat('roof', pts, 2, up)
    B.flat('beam', [p - Vector((0, 0, .12)) for p in pts[::-1]], 1, up)
    t = x0 + .15
    while t < x1:
        for s0, s1, z0, z1 in ((-.035, 0, 0, .035), (0, .035, .035, 0)):
            q = [Vector((t + s0, ey, WALL + z0)), Vector((t + s1, ey, WALL + z1)), Vector((t + s1, my, RIDGE + z1)), Vector((t + s0, my, RIDGE + z0))]
            if (q[1] - q[0]).cross(q[2] - q[0]).z < 0: q.reverse()
            B.flat('roof', q, 2, up)
        t += .30
    # its edges, green
    B.box('fascia', (x0, min(ey, ey + sgn * .03), WALL - .16), (x1, max(ey, ey + sgn * .03), WALL + .02), 2)
    for x in (x0 - .03, x1):
        for face_x, flip in ((x, 1), (x + .03, -1)):
            q = [Vector((face_x, ey, WALL - .16)), Vector((face_x, ey, WALL + .03)), Vector((face_x, my, RIDGE + .03)), Vector((face_x, my, RIDGE - .16))]
            if (q[1] - q[0]).cross(q[2] - q[0]).x * flip > 0: q.reverse()
            B.flat('fascia', q, 2)
B.rod('fascia', [(x0 - .03, my, RIDGE + .01), (x1 + .03, my, RIDGE + .01)], .09, 6)

# posts: 10 along the pond, 9 down the side, a second row inside
def post(x, y, t=.075, top_z=None):
    B.box('post', (x - t, y - t, SLAB), (x + t, y + t, top_z or EAVE - .30), .8, skip='tb')
i = .20
xs = [i + (W - 2 * i) * k / 9 for k in range(10)]
ys = [i + (D - 2 * i) * k / 8 for k in range(9)]
for x in xs: post(x, i); post(x, D - i)
for y in ys[1:-1]: post(i, y); post(W - i, y)
for x in xs[1:-1]: post(x, 2.75, .07, 3.35)
for y in ys[2:-1]: post(2.75, y, .07, 3.45)
for y in (GN + .1, 8.4, 10.8, 13.2, 15.6, GS - .1): post(GE + .1, y, .08, 2.6)
for x in (7.6,): post(x, GN + .1, .08, 2.6); post(x, GS - .1, .08, 2.6)

# the deep brown band under the raised middle, and the ceiling behind it
for lo, hi in (((GE, GN), (GE + .16, GS)), ((GE + .16, GN), (CORE, GN + .16)), ((GE + .16, GS - .16), (CORE, GS))):
    B.box('siding', (*lo, 2.45), (*hi, SKIRT - .05), 1.6)
B.flat('ceiling', [(GE, GS, 3.05), (CORE, GS, 3.05), (CORE, GN, 3.05), (GE, GN, 3.05)], 1.2)

# the serving room: cream boards, brown trim
B.box('cream', (CORE, GN, SLAB), (GW, GS, SKIRT - .02), 1.6, skip='tb')
def panel(side, u0, u1, z0, z1, mat, frame=.09, frame_mat='trim', out=.03):
    """Something flat on a wall. side 'e' (the patio), 'n' (the pond), 's', 'w'; u along the wall from its east or north end"""
    def bx(m, a, b, c, d, t):
        if side == 'e': B.box(m, (CORE - t, GN + a, c), (CORE, GN + b, d))
        elif side == 'w': B.box(m, (GW, GN + a, c), (GW + t, GN + b, d))
        elif side == 'n': B.box(m, (CORE + a, GN - t, c), (CORE + b, GN, d))
        else: B.box(m, (CORE + a, GS, c), (CORE + b, GS + t, d))
    if frame: bx(frame_mat, u0 - frame, u1 + frame, z0 - (frame if z0 > .3 else 0), z1 + frame, out)
    bx(mat, u0, u1, z0, z1, out + .015)
panel('e', 1.1, 2.0, SLAB, 2.15, 'white')                 # the door
B.lathe('steel', (CORE - .09, GN + 1.9, 1.05), [(.03, 0), (.03, .05)], 8)
panel('e', 2.75, 2.95, 1.45, 1.85, 'black', 0)
panel('e', 3.7, 6.2, 1.25, 2.4, 'black', .11)             # the chalkboard
for k in range(5):                                        # (chalk: lines, nothing to read)
    w = random.uniform(.9, 1.9); y = GN + 4.0
    B.box('white', (CORE - .049, y, 2.2 - k * .19), (CORE - .046, y + w, 2.212 - k * .19))
panel('e', 7.1, 8.4, 1.45, 2.2, 'black', .10)             # the television
panel('e', 9.2, 9.75, 1.55, 2.05, 'red', .04); panel('e', 10.3, 10.6, 1.6, 2.05, 'trim', .03, 'white')
B.box('barnwood', (CORE - .62, GN + 6.6, SLAB), (CORE, GS - .8, 1.02), 1.1)
B.box('table', (CORE - .68, GN + 6.5, 1.02), (CORE, GS - .7, 1.07))
panel('n', 1.0, 2.6, 1.2, 2.2, 'glass', .10)              # the window on the pond side, its shelf
B.box('trim', (CORE + 1.76, GN - .05, 1.2), (CORE + 1.84, GN, 2.2))
B.box('table', (CORE + .7, GN - .55, 1.03), (CORE + 4.6, GN, 1.09)); B.box('white', (CORE + .8, GN - .45, SLAB), (CORE + 4.5, GN, 1.03))
B.box('red', (CORE + .95, GN - .48, 1.09), (CORE + 1.5, GN - .12, 1.38)); B.box('white', (CORE + .94, GN - .49, 1.38), (CORE + 1.51, GN - .11, 1.44))
panel('n', 5.3, 6.2, SLAB, 2.15, 'white'); panel('n', 7.2, 8.6, 1.2, 2.2, 'glass', .10)
panel('s', 1.2, 2.1, SLAB, 2.15, 'white'); panel('s', 3.4, 4.8, 1.2, 2.2, 'glass', .10); panel('s', 6.4, 7.8, 1.2, 2.2, 'glass', .10)
panel('w', 2.0, 3.4, 1.2, 2.2, 'glass', .10); panel('w', 5.4, 6.3, SLAB, 2.15, 'white'); panel('w', 8.4, 9.8, 1.2, 2.2, 'glass', .10)

# the oval sign on the fourth post from the corner
cx, cz, rx, rz = xs[3], 1.98, .50, .68
ring = [(cx + rx * math.cos(a), cz + rz * math.sin(a)) for a in [k * 2 * math.pi / 40 for k in range(40)]]
fr = [(x, .085, z) for x, z in ring]
# (seen from the pond, west is to the right)
B.face('cart', fr, [((x - cx) / rx / 2 + .5, (z - cz) / rz / 2 + .5) for x, z in ring])
B.face('trim', [(x, .125, z) for x, z in ring][::-1])
for k in range(40):
    j = (k + 1) % 40
    B.face('trim', [(ring[k][0], .125, ring[k][1]), (ring[j][0], .125, ring[j][1]), (ring[j][0], .085, ring[j][1]), (ring[k][0], .085, ring[k][1])])

# ---- the furniture

def wire_chair(cushion=True, high=False):
    c = Model('c'); s = .76 if high else .44; r = .011
    for x in (-.22, .22):
        c.rod('iron', [(x * 1.1, -.24, 0), (x, -.21, s)], r, 4, caps=False)
        c.rod('iron', [(x * 1.1, .27, 0), (x, .20, s), (x * .95, .27, s + .47)], r, 4, caps=False)
        if not high: c.rod('iron', [(x, -.20, s), (x * 1.12, -.20, s + .21), (x * 1.12, .22, s + .23)], r, 4, caps=False)
    if high:
        for y in (-.23, .24): c.rod('iron', [(-.23, y, .28), (.23, y, .28)], r, 4, caps=False)
    if cushion:
        c.box('red', (-.22, -.22, s), (.22, .20, s + .07), skip='b')
    else: c.box('iron', (-.22, -.22, s - .01), (.22, .20, s + .01))
    # the back: an arch filled with a lattice
    arch = [(.22 * math.cos(a), .235 + .04 * math.sin(a), s + .28 + .24 * math.sin(a)) for a in [k * math.pi / 8 for k in range(9)]]
    c.rod('iron', arch, .013, 4, caps=False)
    for k in range(-2, 3):
        x = k * .085
        c.rod('iron', [(x - .05, .215, s + .10), (x + .05, .262, s + .28 + .22 * math.sqrt(max(0, 1 - ((x + .05) / .23) ** 2)))], .008, 3, caps=False)
        c.rod('iron', [(x + .05, .215, s + .10), (x - .05, .262, s + .28 + .22 * math.sqrt(max(0, 1 - ((x - .05) / .23) ** 2)))], .008, 3, caps=False)
    return c
def table(r, h):
    t = Model('t'); t.lathe('table', (0, 0, h - .035), [(r, 0), (r, .035)], 20, smooth=False, bottom=True)
    t.lathe('iron', (0, 0, .05), [(.035, 0), (.035, h - .08)], 6)
    for k in range(4):
        a = k * math.pi / 2 + .4
        t.rod('iron', [(.03 * math.cos(a), .03 * math.sin(a), .22), (r * .62 * math.cos(a), r * .62 * math.sin(a), 0)], .016, 4, caps=False)
    return t
low_red, low_bare, high_bare = wire_chair(), wire_chair(False), wire_chair(False, True)
T1, T2, T3 = table(.60, .73), table(.45, .73), table(.45, 1.04)
def seat(x, y, kind, turn):
    tb, ch, n, d = {'round': (T1, low_red, 4, .80), 'small': (T2, low_bare, 3, .66), 'high': (T3, high_bare, 4, .68)}[kind]
    B.add(tb, (x, y, SLAB))
    for k in range(n):
        a = turn + k * 2 * math.pi / n + random.uniform(-.12, .12); q = d + random.uniform(-.05, .12)
        # (a chair faces its -Y: turned so that is the table)
        B.add(ch, (x + q * math.cos(a), y + q * math.sin(a), SLAB), a - math.pi / 2 + random.uniform(-.25, .25))
for x, y, kind, turn in ((1.55, 1.6, 'high', .7), (4.15, 1.55, 'high', .3), (6.7, 1.5, 'high', .9), (1.5, 4.2, 'round', .5), (4.1, 4.3, 'round', .2),
                         (1.5, 7.0, 'round', .9), (1.5, 9.6, 'round', .3), (1.5, 12.2, 'round', .6), (1.5, 14.7, 'small', .3), (1.55, 17.3, 'round', .2),
                         (4.0, 7.2, 'round', .1), (4.0, 10.0, 'round', .7), (4.0, 12.8, 'round', .4), (4.0, 15.6, 'round', .8), (4.6, 18.6, 'small', .2),
                         (7.4, 7.6, 'round', .5), (7.4, 10.3, 'round', .15), (7.4, 13.1, 'round', .75), (7.4, 15.9, 'round', .4), (8.6, 4.4, 'small', .8),
                         (14.5, 1.5, 'round', .5), (17.1, 1.5, 'small', .3), (19.8, 1.5, 'round', .1), (22.0, 4.2, 'round', .6), (22.0, 8.4, 'small', .4), (22.0, 12.6, 'round', .3)):
    seat(x, y, kind, turn)
# the barrels and pots by the oval sign, two grills
def barrel(x, y):
    B.lathe('barrel', (x, y, SLAB), [(.27, 0), (.32, .25), (.335, .45), (.32, .65), (.27, .90)], 18, uvs=2)
    for z, r in ((.10, .297), (.27, .328), (.63, .328), (.80, .297)): B.lathe('steel', (x, y, SLAB + z - .02), [(r + .004, 0), (r + .004, .04)], 18)
barrel(9.6, .85); barrel(8.95, 2.0); barrel(10.0, 4.9)
B.lathe('red', (10.35, .8, SLAB), [(.16, 0), (.23, .42)], 14)
for x in (11.7, 13.0):
    B.box('black', (x - .38, 4.9, SLAB + .75), (x + .38, 5.4, SLAB + 1.0))
    B.rod('black', [(x - .38, 5.15, SLAB + 1.02), (x + .38, 5.15, SLAB + 1.02)], .22, 10)
    for dx in (-.34, .34):
        for y in (4.94, 5.36): B.rod('iron', [(x + dx, y, SLAB), (x + dx, y, SLAB + .75)], .018, 4, caps=False)

# strings of lights
def lights(a, b, sag=.16, every=1.05):
    a, b = Vector(a), Vector(b); n = max(2, round((b - a).length / every))
    at = lambda t: a.lerp(b, t) - Vector((0, 0, sag * 4 * t * (1 - t)))
    B.rod('black', [at(k / 8) for k in range(9)], .007, 3, caps=False)
    for k in range(n):
        p = at((k + .5) / n)
        B.lathe('black', p - Vector((0, 0, .07)), [(.016, 0), (.016, .07)], 5)
        B.lathe('bulb', p - Vector((0, 0, .155)), [(.012, 0), (.032, .025), (.034, .05), (.016, .09)], 7, bottom=True)
z = 2.52
for a, b in zip(xs, xs[1:]): lights((a, .34, z), (b, .34, z), .12, 1.3)
for a, b in zip(ys, ys[1:]): lights((.34, a, z), (.34, b, z), .12, 1.25)
for k in range(1, 8): lights((xs[k], 2.75, 2.75), (xs[k + 1], 2.75, 2.75), .15, 1.3)
for k in range(2, 7): lights((2.75, ys[k], 2.75), (2.75, ys[k + 1], 2.75), .15, 1.25)
lights((2.75, 2.75, 2.75), (xs[0] + .1, .3, 2.5)); lights((GE + .1, 8.4, 2.5), (2.75, ys[3], 2.75))
for y in (8.4, 13.2): lights((GE + .2, y, 2.85), (CORE, y, 2.85), .2)
B.make()

# ---------------------------------------------------------------- the boulder with the course's name

R = Model('boulder_sign')
import bmesh
bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=5, radius=1)
def rock_at(v):
    p = Vector((v.x * .70, v.y * .44, v.z * .66))
    # (squared off a little, its top sloping down to the left as you face it)
    p.x = math.copysign(.70 * abs(v.x) ** .78, v.x); p.z = math.copysign(.66 * abs(v.z) ** .75, v.z); p.y = math.copysign(.44 * abs(v.y) ** .7, v.y)
    if p.z > 0: p.z *= 1.0 + .22 * min(1, max(-1.6, p.x / .5))
    n = noise.fractal(v * 1.6 + Vector((3, 7, 1)), 1.0, 2.1, 6) * .085 + noise.fractal(Vector((v.x * 2.5, v.y * 2.5, v.z * 9)), .9, 2, 5) * .028
    flat = 1 - .75 * max(0, -v.y) ** 2           # (smoother in front, where the letters are)
    return p + v * n * flat
for f in bm.faces:
    pts, uv = [], []
    ax = max(range(3), key=lambda k: abs(f.normal[k]))
    for v in f.verts:
        p = rock_at(v.co) + Vector((0, 0, .50)); pts.append(p)
        uv.append(((p.y if ax == 0 else p.x) / 1.1, (p.y if ax == 2 else p.z) / 1.1))
    if max(p.z for p in pts) > -.14: R.face('rock', pts, uv, True)
bm.free()
R.make()
front = min(v.co.y for v in R.obs[0].data.vertices)
font = next((bpy.data.fonts.load(p) for p in ('C:/Windows/Fonts/PLAYBILL.TTF', 'C:/Windows/Fonts/ROCKB.TTF', 'C:/Windows/Fonts/rockb.ttf', 'C:/Windows/Fonts/georgiab.ttf') if os.path.exists(p)), None)
print('FONT', font and font.filepath)
L = Model('letters')
def words(text, x0, x1, z0, z1):
    """Cut out of plate, filling a rectangle as you face it (x to your right)"""
    cu = bpy.data.curves.new('t', 'FONT'); cu.body = text; cu.extrude = .5; cu.resolution_u = 3
    if font: cu.font = font
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob); bpy.context.view_layer.update()
    me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    q = [v.co for v in me.vertices]; ax, bx, ay, by = min(v.x for v in q), max(v.x for v in q), min(v.y for v in q), max(v.y for v in q)
    put = lambda v: Vector((x0 + (v.x - ax) / (bx - ax) * (x1 - x0), front - .012 - v.z * .012, z0 + (v.y - ay) / (by - ay) * (z1 - z0)))
    for p in me.polygons: L.face('green', [put(me.vertices[k].co) for k in p.vertices])
    bpy.data.objects.remove(ob)
words('MAJESTIC', -.30, .30, .72, .88); words('SPRINGS', -.13, .36, .52, .68); words('19TH HOLE', -.32, .56, .25, .47)
for x0, x1, z0 in ((-.33, .52, .685), (-.33, .56, .48)): L.box('green', (x0, front - .018, z0), (x1, front - .006, z0 + .028))
L.box('green', (.505, front - .018, .51), (.52, front - .006, .88))
L.face('pennant', [(.505, front - .015, .88), (.505, front - .015, .76), (.35, front - .015, .82)][::-1])
L.parts['pennant'].append(([p.copy() for p in L.parts['pennant'][0][0][::-1]], None, None))
for x, z_ in ((-.29, .695), (.48, .695), (-.28, .49), (.44, .49)): L.rod('green', [(x, front - .01, z_), (x, front + .16, z_)], .008, 4)
L.make(); R.obs += L.obs

# ---------------------------------------------------------------- the trash can

C = Model('trash_can')
C.lathe('can', (0, 0, 0), [(.33, 0), (.33, .80), (.35, .80), (.35, .86), (.20, .92)], 8, math.pi / 8, False)
C.lathe('black', (0, 0, .90), [(.15, 0), (.15, .025)], 12)
C.make()

# ---------------------------------------------------------------- the flag, on the corner post

F = Model('flag')
# (its foot, on the ground inside the post: the game stands an object on its lowest point)
F.box('steel', (.0, .0, 0), (.02, .02, .02))
foot = Vector((-.09, 0, 1.55)); way = Vector((-.74, -.12, .66)).normalized(); tip = foot + way * 1.75
F.rod('post', [foot, tip], .014, 6); F.lathe('post', tip - Vector((0, 0, .01)), [(.012, 0), (.03, .025), (.012, .055)], 8, bottom=True)
F.box('steel', (-.12, -.04, 1.47), (-.075, .04, 1.62))
NU, NV = 28, 12
def cloth(u, v):                                 # u out from the pole, v down it
    p = tip - way * (.05 + v * .88)
    out = Vector((-.12, .97, -.20)).normalized()
    p = p + out * (u * 1.42) + Vector((0, 0, -.22 * u * u))
    w = .075 * u ** .6
    return p + Vector((.86, .1, .5)) * w * math.sin(u * 9.5 + v * 1.7) + Vector((0, 0, .03)) * math.sin(u * 14 + v * 3) * u
for a in range(NU):
    for b in range(NV):
        q = [(a / NU, b / NV), ((a + 1) / NU, b / NV), ((a + 1) / NU, (b + 1) / NV), (a / NU, (b + 1) / NV)]
        pts, uv = [cloth(*k) for k in q], [(k[0], 1 - k[1]) for k in q]
        F.face('flag', pts, uv, True)
        F.face('flag', [p + Vector((.004, 0, .002)) for p in pts[::-1]], uv[::-1], True)
F.make()

for m, folder in ((B, 'objects'), (R, 'objects'), (C, 'objects'), (F, 'objects')): m.export(folder)

# ---------------------------------------------------------------- the scene as it stands there, to look at

R.obs[-1 - len(L.obs)].location = (-2.5, .3, 0); L.obs[-1].location = (-2.5, .3, 0)
for o in (R.obs[-1 - len(L.obs)], L.obs[-1]): o.rotation_euler[2] = math.radians(-62)
C.obs[-1].location = (-.55, 3.1, 0); F.obs[-1].location = (.2, .2, SLAB)
sc = bpy.context.scene
bpy.ops.mesh.primitive_plane_add(size=160, location=(10, 10, -.001))
lawn = bpy.context.object; lawn.name = 'Lawn (only for looking)'; lawn.data.materials.append(material('lawn', colour=(.07, .13, .03), rough=1))
sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 3; sun.data.angle = .05
sun.rotation_euler = (math.radians(48), 0, math.radians(-35)); sc.collection.objects.link(sun)
sc.world = sc.world or bpy.data.worlds.new('World'); sc.world.use_nodes = True
bg = sc.world.node_tree.nodes.get('Background') or sc.world.node_tree.nodes.new('ShaderNodeBackground')
bg.inputs[0].default_value = (.55, .65, .80, 1); bg.inputs[1].default_value = .8
cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera')); sc.collection.objects.link(cam); sc.camera = cam
try: sc.render.engine = 'BLENDER_EEVEE'
except TypeError: sc.render.engine = 'BLENDER_EEVEE_NEXT'
sc.view_settings.view_transform = 'Standard'
def shot(name, at, to, mm, size):
    cam.location = at; cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
    cam.data.sensor_fit = 'HORIZONTAL'; cam.data.lens = mm
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.filepath = os.path.join(WORK, name + '.png'); bpy.ops.render.render(write_still=True)
# (the two photos' own places, then round the back and from above)
if '--no-pictures' not in sys.argv:
    shot('view_corner', (-5.6, -3.4, 1.6), (4.6, 6.0, 1.9), 27, (1000, 1000))
    shot('view_pond', (-12.0, -13.2, 1.7), (7.0, 7.2, 2.6), 27, (1400, 800))
    shot('view_back', (38, 32, 7), (12, 10, 2.5), 32, (1200, 750))
    shot('view_above', (12, 10.5, 42), (12, 10, 0), 40, (900, 800))
    shot('view_patio', (.9, 5.6, 1.75), (10, 11.0, 1.5), 20, (1200, 800))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(WORK, 'majestic_19th_hole.blend'))
print('DONE')
