# Majestic Springs' red barn by the 7th, its black silo and the wagon in front, as mod models:
#   blender --background --factory-startup --python build_barn.py -- <mod folder> <folder for the .blend and pictures>
#
# Measured from the course's aerial photo and one photo from across the pond (28 Dec 2026).
# Space: X east along the logo wall and Y north from the barn's south-west corner, Z up from the grass
# there, metres. So the front (Blender's -Y, glTF's +Z) is the wall with the logo. The barn is set in a
# bank: the ground at the back is about 2 m higher, and rises against its walls.

import bpy, bmesh, math, os, random, sys
import numpy as np
from mathutils import Vector, noise

MOD, WORK = sys.argv[sys.argv.index('--') + 1:][:2]
random.seed(7); rng = np.random.default_rng(7)
os.makedirs(os.path.join(WORK, 'textures'), exist_ok=True)
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'kit.py'), encoding='utf8').read())

L, D, SE, RIDGE, NE, RY, DOWN = 19.3, 11.05, 5.45, 10.3, 7.85, 7.07, -.7

def paint(fade):                                 # red boards, weathered: streaks and faded patches
    n, st, pt = fbm(1024, 1024, 5, 5, 6), fbm(1024, 1024, 2, 90, 4), fbm(1024, 1024, 3, 6, 5)
    c = mix((.36, .055, .045), (.50, .10, .08), np.clip(n * .5 + st * .5, 0, 1))
    k = np.clip((pt * .6 + st * .4 - (1 - fade)) * 3, 0, 1) * .55
    return c * (1 - k)[..., None] + np.array((.66, .30, .25)) * k[..., None]
P['red'] = picture('barn_red', boards(paint(.38), 16, .80))
P['redw'] = picture('barn_red_faded', boards(paint(.50), 16, .84))
P['roof'] = picture('barn_roof', boards(mix((.018, .020, .024), (.042, .045, .052), np.clip(fbm(1024, 1024, 3, 60, 4) * .6 + fbm(1024, 1024, 4, 4, 6) * .4, 0, 1)), 4, .6))
s = mix((.020, .020, .021), (.045, .045, .045), np.clip(fbm(1024, 1024, 5, 7, 6) * .6 + fbm(1024, 1024, 2, 60, 3) * .4, 0, 1))
P['silo'] = picture('silo', s)
P['wood'] = picture('wagon_wood', wood((.30, .24, .18), (.50, .42, .33)))
P['stone'] = picture('stone', mix((.42, .38, .32), (.66, .61, .53), fbm(512, 512, 8, 6)))
for k, r in (('red', .8), ('redw', .85), ('roof', .95), ('silo', .75), ('wood', .85), ('stone', .95)): M[k] = material(k, k, rough=r)
M['white'] = material('white', colour=(.62, .57, .50), rough=.7)
M['seam'] = material('seam', colour=(.045, .008, .006), rough=.9)
M['logo'] = material('logo', colour=(.20, .13, .075), rough=.8)
M['line'] = material('line', colour=(.030, .010, .008), rough=.8)
M['ball'] = material('ball', colour=(.78, .76, .72), rough=.5)
M['dark'] = material('dark', colour=(.012, .012, .013), rough=.7)
M['joint'] = material('joint', colour=(.006, .006, .006), rough=.9)
M['cream'] = material('cream', colour=(.60, .47, .28), rough=.75)
M['box'] = material('box', colour=(.40, .015, .015), rough=.5)
M['green'] = material('green', colour=(.03, .035, .028), rough=.7)

# ---------------------------------------------------------------- the barn

B = Model('barn')
def wall(mat, pts, out, tile=3.0):
    pts = [Vector(p) for p in pts]
    if (pts[1] - pts[0]).cross(pts[2] - pts[0]).dot(Vector(out)) < 0: pts.reverse()
    B.flat(mat, pts, tile)
wall('red', [(0, 0, DOWN), (L, 0, DOWN), (L, 0, SE), (0, 0, SE)], (0, -1, 0))
wall('red', [(0, D, DOWN), (L, D, DOWN), (L, D, NE), (0, D, NE)], (0, 1, 0))
for x, s, m in ((0, -1, 'redw'), (L, 1, 'red')): wall(m, [(x, 0, DOWN), (x, D, DOWN), (x, D, NE), (x, RY, RIDGE), (x, 0, SE)], (s, 0, 0))

# the roof: two slopes with a little overhang, standing seams, dark edges
o, th = .28, .10
sS, sN = (RIDGE - SE) / RY, (RIDGE - NE) / (D - RY)
for (y0, z0), (y1, z1) in (((-o, SE - sS * o), (RY, RIDGE)), ((D + o, NE - sN * o), (RY, RIDGE))):
    up = Vector((0, y1 - y0, z1 - z0)); lift = Vector((0, 0, th))
    q = [Vector(p) for p in ((-o, y0, z0), (L + o, y0, z0), (L + o, y1, z1), (-o, y1, z1))]
    if (q[1] - q[0]).cross(q[2] - q[0]).z < 0: q.reverse()
    B.flat('roof', [p + lift for p in q], 2.4, up); B.flat('dark', q[::-1], 1, up)
    B.box('dark', (-o, min(y0, y0) - .01, z0), (L + o, y0 + .01, z0 + th))
    for x, s in ((-o, -1), (L + o, 1)):
        e = [Vector((x, y0, z0)), Vector((x, y0, z0 + th)), Vector((x, y1, z1 + th)), Vector((x, y1, z1))]
        if (e[1] - e[0]).cross(e[2] - e[0]).x * s < 0: e.reverse()
        B.flat('white' if x < 0 and y0 < 0 else 'dark', e)
    x = -o + .3
    while x < L + o - .1:
        for a, b, za, zb in ((-.025, 0, 0, .035), (0, .025, .035, 0)):
            r = [Vector((x + a, y0, z0 + th + za)), Vector((x + b, y0, z0 + th + zb)), Vector((x + b, y1, z1 + th + zb)), Vector((x + a, y1, z1 + th + za))]
            if (r[1] - r[0]).cross(r[2] - r[0]).z < 0: r.reverse()
            B.flat('roof', r, 2.4, up)
        x += .6
B.rod('roof', [(-o, RY, RIDGE + th), (L + o, RY, RIDGE + th)], .10, 6)

# white boards up the corners
for x, y, z in ((0, 0, SE), (L, 0, SE), (0, D, NE), (L, D, NE)):
    B.box('white', (x - .025 if not x else x - .11, y - .025 if not y else y - .11, DOWN), (x + .11 if not x else x + .025, y + .11 if not y else y + .025, z - .05), skip='tb')
# the joints between its sheets
j = .012
def sj(x, z0, z1): B.box('seam', (x - .013, -j, z0), (x + .013, 0, z1), skip='s')
def wj(y, z0, z1): B.box('seam', (-j, y - .013, z0), (0, y + .013, z1), skip='e')
B.box('seam', (.1, -j, 3.13), (L - .1, 0, 3.16), skip='s')
for x in (2.4, 4.85, 7.3, 9.75, 12.2, 14.6, 17.0): sj(x, 3.15, SE - .1); sj(x + .02, DOWN, 3.14)
top = lambda y: SE + sS * y if y < RY else NE + sN * (D - y)
for z in (2.45, 4.9, 7.35):
    y1 = D if z < NE else RY + (RIDGE - z) / sN
    y0 = 0 if z < SE else (z - SE) / sS
    B.box('seam', (-j, y0 + .05, z - .013), (0, y1 - .05, z + .013), skip='e')
for k, y in enumerate((1.9, 4.2, 6.5, 8.8)): wj(y, DOWN, 2.45); wj(y + .5 * (k % 2), 2.45, 4.9); wj(y, 4.9, min(top(y) - .1, 9.6))
# a sliding door and its rail on the west wall, a patch of the stone foundation
B.box('redw', (-.07, 1.3, DOWN), (-.02, 5.0, 2.4), 3); B.box('seam', (-.10, 1.2, 2.40), (0, 8.2, 2.47))
B.box('stone', (-.03, 7.3, DOWN), (0, 8.6, 2.0), 1.2)
# doors on the uphill side, where hay went in
B.box('red', (7.2, D + .02, 1.2), (12.1, D + .08, 5.7), 3); B.box('white', (9.62, D + .08, 1.2), (9.68, D + .09, 5.7)); B.box('seam', (4.8, D, 5.7), (14.5, D + .12, 5.8))
B.box('box', (18.2, -.28, 2.15), (18.5, 0, 2.5)); B.box('dark', (18.15, -.34, 2.5), (18.55, 0, 2.55))

# the cupola on the ridge
cx, w, zt = 10.1, .72, 11.35
B.box('red', (cx - w, RY - w, RIDGE - .75), (cx + w, RY + w, zt), 3, skip='b')
for s in (-1, 1):
    y = RY + s * w; lo, hi = sorted((y, y + s * .02))
    for a in (-.36, .36): B.box('white', (cx + a - .24, lo, RIDGE + .28), (cx + a + .24, hi, zt - .12)); B.box('dark', (cx + a - .15, lo - .012, RIDGE + .38), (cx + a + .15, hi + .012, zt - .2))
    x = cx + s * w; lo, hi = sorted((x, x + s * .02))
    B.box('white', (lo, RY - w, zt - .1), (hi, RY + w, zt))
v = w + .16
c4 = [Vector((cx + a * v, RY + b * v, zt)) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; peak = Vector((cx, RY, zt + .42))
for k in range(4): B.flat('roof', [c4[k], c4[(k + 1) % 4], peak], 2.4, (peak - (c4[k] + c4[(k + 1) % 4]) / 2))
B.face('dark', c4[::-1])

# the course's name, painted on: flat pieces a few mm off the wall
OX, OZ, RX, RZ = 9.80, 2.86, 3.62, 1.63
for k in range(72):
    a, b = k * math.tau / 72, (k + 1) * math.tau / 72
    q = lambda t, s: (OX + (RX + s) * math.cos(t), -.018, OZ + (RZ + s) * math.sin(t))
    B.face('line', [q(a, -.035), q(a, .035), q(b, .035), q(b, -.035)])
def words(text, face, x0, x1, z0, z1, mat='logo'):
    cu = bpy.data.curves.new('t', 'FONT'); cu.body = text; cu.resolution_u = 4; cu.font = bpy.data.fonts.load('C:/Windows/Fonts/' + face)
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob); bpy.context.view_layer.update()
    me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); q = [v.co for v in me.vertices]
    ax, bx, ay, by = min(v.x for v in q), max(v.x for v in q), min(v.y for v in q), max(v.y for v in q)
    put = lambda v: Vector((x0 + (v.x - ax) / (bx - ax) * (x1 - x0), -.024, z0 + (v.y - ay) / (by - ay) * (z1 - z0)))
    for p in me.polygons:
        f = [put(me.vertices[k].co) for k in p.vertices]
        if (f[1] - f[0]).cross(f[2] - f[0]).y > 0: f.reverse()
        B.face(mat, f)
    bpy.data.objects.remove(ob)
words('M', 'georgia.ttf', 6.95, 8.10, 2.90, 4.02); words('AJEST', 'georgia.ttf', 8.12, 11.42, 2.92, 3.66); words('C', 'georgia.ttf', 11.90, 12.62, 2.90, 3.70)
# (its I is a tee with a ball on it)
B.face('logo', [(11.62, -.024, 2.86), (11.70, -.024, 2.86), (11.75, -.024, 3.62), (11.86, -.024, 3.74), (11.46, -.024, 3.74), (11.57, -.024, 3.62)])
B.lathe('ball', (11.70, 0, 4.14), [(.0, -.40), (.16, -.366), (.28, -.284), (.365, -.16), (.40, 0), (.365, .16), (.28, .284), (.16, .366), (.02, .40)], 20)
for mat in ('ball',):                            # (a flat disc, not a whole ball sticking out)
    for pts, uv, sm in B.parts[mat]:
        for p in pts: p.y = -.05 + p.y * .12
wave = lambda t: 2.62 + .13 * math.sin(t * math.tau + .5) + .0 * t
for k in range(30):
    a, b = k / 30, (k + 1) / 30; hw = lambda t: .035 + .10 * math.sin(math.pi * min(1, max(0, t))) ** .6
    X = lambda t: 6.75 + 6.3 * t
    B.face('logo', [(X(a), -.024, wave(a) - hw(a)), (X(b), -.024, wave(b) - hw(b)), (X(b), -.024, wave(b) + hw(b)), (X(a), -.024, wave(a) + hw(a))])
words('Springs', 'segoepr.ttf', 7.55, 10.4, 1.60, 2.36)
B.make()

# ---------------------------------------------------------------- the silo: rings of black blocks, open at the top

S = Model('silo'); R, H, rows, n = 2.15, 10.65, 11, 36
S.lathe('silo', (0, 0, DOWN), [(R, 0), (R, H - DOWN)], n, uvs=4)
S.parts['silo'].pop()
S.lathe('silo', (0, 0, H), [(R + .03, -.10), (R + .03, .02)], n, uvs=4); S.parts['silo'].pop()
for k in range(n):                               # (its rim and, inside, dark)
    a, b = k * math.tau / n, (k + 1) * math.tau / n; c = lambda t, r, z: (r * math.cos(t), r * math.sin(t), z)
    S.face('silo', [c(a, R - .16, H + .02), c(a, R + .03, H + .02), c(b, R + .03, H + .02), c(b, R - .16, H + .02)])
    S.face('dark', [c(b, R - .16, H + .02), c(b, R - .16, H - 1.5), c(a, R - .16, H - 1.5), c(a, R - .16, H + .02)])
S.face('dark', [(math.cos(k * math.tau / n) * (R - .16), math.sin(k * math.tau / n) * (R - .16), H - 1.5) for k in range(n)])
for r in range(1, rows):
    z = r * H / rows
    S.lathe('joint', (0, 0, z), [(R + .006, -.012), (R + .006, .012)], n); S.parts['joint'].pop()
for r in range(rows):
    for k in range(9):
        a = (k + .5 * (r % 2)) * math.tau / 9; q = Vector((math.cos(a), math.sin(a), 0)); t = Vector((-q.y, q.x, 0)) * .012
        z0, z1 = r * H / rows, (r + 1) * H / rows
        S.face('joint', [q * (R + .006) - t + Vector((0, 0, z0)), q * (R + .006) + t + Vector((0, 0, z0)), q * (R + .006) + t + Vector((0, 0, z1)), q * (R + .006) - t + Vector((0, 0, z1))])
S.make()

# ---------------------------------------------------------------- the wagon

W = Model('wagon')
def wheel(x, y, r):
    for k in range(20):
        a, b = k * math.tau / 20, (k + 1) * math.tau / 20
        W.rod('cream', [(x + r * math.cos(a) * .95, y, r + r * math.sin(a) * .95), (x + r * math.cos(b) * .95, y, r + r * math.sin(b) * .95)], .035, 4, caps=False)
    for k in range(12):
        a = k * math.tau / 12; W.rod('cream', [(x, y, r), (x + r * .93 * math.cos(a), y, r + r * .93 * math.sin(a))], .018, 4, caps=False)
    W.rod('cream', [(x, y - .12, r), (x, y + .12, r)], .075, 8)
for x, r in ((-1.62, .53), (1.62, .46)):
    for y in (-.72, .72): wheel(x, y, r)
    W.rod('wood', [(x, -.70, r), (x, .70, r)], .05, 6)
W.box('wood', (-2.0, -.055, .52), (2.05, .055, .63), 1, (1, 0, 0))
W.box('wood', (-1.0, -.50, .66), (.95, .50, .72), 1, (1, 0, 0))
for y in (-.50, .46): W.box('green', (-1.0, y, .72), (.95, y + .04, .95), 1, (1, 0, 0))
for x in (-1.0, .91): W.box('green', (x, -.46, .72), (x + .04, .46, .95))
W.box('green', (.30, -.44, .95), (.36, .44, 1.12)); W.box('green', (.75, -.44, .95), (.81, .44, 1.12))
W.box('wood', (.22, -.56, 1.12), (.92, .56, 1.17)); W.box('box', (1.9, -.06, .50), (2.2, .06, .58))
W.make()

for m in (B, S, W): m.export('objects')

# ---------------------------------------------------------------- to look at

S.obs[-1].location = (-3.88, 9.54, 0); W.obs[-1].location = (9.9, -1.25, 0)
sc = bpy.context.scene
bpy.ops.mesh.primitive_plane_add(size=300, location=(0, 0, -.001)); bpy.context.object.data.materials.append(material('lawn', colour=(.07, .13, .03), rough=1)); bpy.context.object.name = 'Lawn (only for looking)'
sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 3; sun.rotation_euler = (math.radians(50), 0, math.radians(-50)); sc.collection.objects.link(sun)
sc.world = bpy.data.worlds.new('W'); sc.world.use_nodes = True
bg = sc.world.node_tree.nodes.get('Background') or sc.world.node_tree.nodes.new('ShaderNodeBackground'); bg.inputs[0].default_value = (.45, .6, .85, 1); bg.inputs[1].default_value = .8
cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera')); sc.collection.objects.link(cam); sc.camera = cam
sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'
def shot(name, at, to, mm, size):
    cam.location = at; cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler(); cam.data.lens = mm
    sc.render.resolution_x, sc.render.resolution_y = size; sc.render.filepath = os.path.join(WORK, name + '.png'); bpy.ops.render.render(write_still=True)
if '--no-pictures' not in sys.argv:              # (from where the photo was taken, and the back)
    shot('barn_photo', (-52.2, -47.6, -1.0), (6, 4, 5.0), 75, (1400, 800))
    shot('barn_back', (34, 34, 9), (8, 5, 4), 40, (1100, 700))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(WORK, 'majestic_barn.blend')); print('DONE')
