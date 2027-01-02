# Shapes, pictures and materials for Majestic Springs' models (taken from build_19th_hole.py): run inside a script
# that has MOD, WORK and rng (exec)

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

P, M = {}, {}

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

