"""Build the course cast in Blender 5.3. Run in a fresh background session.
All pattern dimensions are in cm. X is forward, Y to the subject's left.
"""
import bpy
import math
from math import cos, sin, radians, pi, tau, exp
from mathutils import Vector as V, Matrix
from mathutils.bvhtree import BVHTree
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1]/'unreal/OpenTeeGolf/CoursePeople'
OUT.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
X, Y, Z = V((1,0,0)), V((0,1,0)), V((0,0,1))
white = (.79,.78,.72)
coal = (.009,.012,.016)
navy = (.012,.028,.056)
leather = (.043,.02,.012)
silver = (.33,.357,.37)
green = (.009,.076,.052)

def tint(c, k):
    return tuple(min(1,max(0,u*k)) for u in c)

def rot(a, axis):
    return Matrix.Rotation(radians(a), 3, axis)

class Shape:
    def __init__(self):
        self.xyz, self.colors, self.faces = [], [], []
        self.base, self.basis = V(), Matrix.Identity(3)

    def vert(self, p, c):
        self.xyz.append(self.base + self.basis@V(p))
        self.colors.append(c)
        return len(self.xyz)-1

    def strip(self, rows, close=True):
        for a,b in zip(rows,rows[1:]):
            for j in range(len(a) if close else len(a)-1):
                k = (j+1)%len(a)
                self.faces.append((a[j],a[k],b[k],b[j]))
        if close:
            self.faces.extend([rows[0][::-1],rows[-1]])

    def section(self, rings, c, n=20, ref=X, cloth=0, flat=False):
        # Cross sections follow the centreline. Each ring carries its own
        # front/side radii, shading and gathered fabric displacement.
        points = [V(r[0]) for r in rings]
        rows = []
        for i,(p,r) in enumerate(zip(points,rings)):
            axis = Z if flat else (points[min(i+1,len(points)-1)]-points[max(0,i-1)]).normalized()
            b = axis.cross(ref).normalized()
            a = b.cross(axis)
            light = r[3] if len(r)>3 else 1
            row = []
            for j in range(n):
                t = tau*j/n
                f = cloth*(.034*sin(7*t+p.z*.15)+.023*cos(11*t-p.z*.32)+.027*sin(3*t+p.z*.65))
                q = p + (a*(cos(t)*r[1])+b*(sin(t)*r[2]))*(1+f)
                row.append(self.vert(q,tint(c,light*(1+f*2.8))))
            rows.append(row)
        self.strip(rows)

    def tube(self, line, radius, color, n=8):
        axis=(V(line[-1])-V(line[0])).normalized()
        ref = min([X,Y,Z],key=lambda u:abs(u.dot(axis)))
        self.section([(p,radius,radius) for p in line],color,n,ref)

    def oval(self, p, radii, c, n=14, twist=None):
        rows=[]
        for i in range(9):
            a=(i-4)*.388
            row=[]
            for j in range(n):
                t=tau*j/n
                q=V((cos(t)*cos(a)*radii[0],sin(t)*cos(a)*radii[1],sin(a)*radii[2]))
                row.append(self.vert(V(p)+(twist@q if twist else q),tint(c,.93+.07*sin(a))))
            rows.append(row)
        self.strip(rows)

    def place(self, pos=V(), orientation=Matrix.Identity(3)):
        self.base,self.basis=V(pos),orientation

# Use just the head and neck of the CC0 hm08 mesh.
def read_heads():
    source, faces = [], []
    for line in (HERE/'base.obj').read_text().splitlines():
        if line.startswith('v '):
            source.append(V([float(k) for k in line.split()[1:]]))
        if line.startswith('g helper-'): break
        if line.startswith('f '):
            f=[int(s.split('/')[0])-1 for s in line.split()[1:]]
            if min(source[i].y for i in f)>5.89: faces.append(f)
    heads={}
    for key,file in zip('mawf',('caucasian-male-young','african-male-young','caucasian-male-old','asian-female-young')):
        model=source.copy()
        for line in (HERE/(file+'.target')).read_text().splitlines():
            if not line or line.startswith('#'): continue
            i,*d=line.split()
            model[int(i)]=source[int(i)]+V([float(x) for x in d])
        eye=sum(model[13606:13614],V())/8
        heads[key]=[V(((p.z-eye.z)*10+8,p.x*10,(p.y-eye.y)*10)) for p in model]
    return heads,faces

heads,facets=read_heads()

def portrait(m,key,skin,cap):
    female=key=='f'
    hair={'m':(.032,.016,.009),'w':(.186,.165,.146),'a':(.013,.007,.005),'f':(.028,.012,.007)}[key]
    ix={}
    for face in facets:
        for i in face:
            if i in ix: continue
            p=heads[key][i]
            x,y,z=p
            # Cheeks, lips, beard shadow and the shadow below the hat.
            mouth=exp(-((z+6.5)/1.05)**2-(y/2.65)**4) if x>7 else 0.
            color=tuple(a*(1-mouth)+b*mouth for a,b in zip(skin,tint(skin,1)[:1]+(skin[1]*.42,skin[2]*.63)))
            if not female and x>4 and z< -4.4:
                k=min(.46,(-4.4-z)*.07)*(1-mouth)
                color=tuple(a*(1-k)+b*k for a,b in zip(color,hair))
            ix[i]=m.vert(p,tint(color, .72 if z>1 else .75 if z< -10 else 1))
        m.faces.append([ix[i] for i in face])
    m.oval((-4,0,.3),(6.1,7.1,7.38),hair,24)
    if female:
        m.section([((-8,0,1),3.8,3.2),((-12,0,-2),2.4,2.4),((-15,0,-7),3.1,3.8),((-14,0,-16),2.7,3),((-12,0,-21),.5,1)],hair,18,Y,.6)
    # Curved sport lenses with separate temple pieces and bridge.
    for s in (-1,1):
        m.oval((2.5,s*6.68,1.2),(2.4,.76,3.25),hair)
        m.oval((10.05,s*3.75,.14),(.88,3.39,2.30),coal,20,rot(-s*24,Z))
        m.oval((10.34,s*3.88,.06),(.77,3.06,1.98),(.014,.034,.05),20,rot(-s*24,Z))
        m.tube([(10.9,s*1,1.2),(10.45,s*4.2,2.04),(8.4,s*6.9,1.31),(4,s*7.52,.75),(.12,s*7.58,.52)],.31,coal)
        m.tube([(8.6,s*6.9,1.3),(6.5,s*7.33,1.02)],.12,silver)
    m.tube([(10.74,-1.4,.7),(11.24,0,1.),(10.74,1.4,.7)],.33,coal)
    # Baseball cap, deep curved bill, piping and crown seams.
    rings=[((.5,0,2.8),10.9,8.25,.62),((.5,0,3.28),11,8.36,1),((.5,0,5.5),10.8,8.2,1),((.5,0,8.4),9.6,7.42,1),((.5,0,10.45),6.82,5.64,1),((.5,0,11.68),3.41,3.1,1),((.5,0,11.91),.83,.8,1)]
    m.section(rings,cap,30,flat=True)
    for j in range(6):
        a=tau*(j+.5)/6
        m.tube([V(p)+V((cos(a)*rx,sin(a)*ry,0)) for p,rx,ry,k in rings],.075,tint(cap,.64),5)
    m.oval((.5,0,11.98),(.72,.72,.37),cap,10)
    rows=[]
    for u,h in [(0,0),(.5,-.2),(1,-.84),(1,-1.31),(.5,-.7),(0,-.48)]:
        row=[]
        for j in range(21):
            t=(j-10)/10
            row.append(m.vert((5.3+4.4*(1-t*t)+u*(7.6-2.1*t*t),7.94*t,4.23-1.93*t*t+h),tint(cap,.48 if h< -1 else .88)))
        rows.append(row)
    m.strip(rows,False)
    for j in [0,-1]:
        m.faces.append([r[j] for r in rows])
    m.oval((11.29,0,6.54),(.31,1.37,.91),green if cap==white else white,12,rot(-15,Y))

def polo(m,shirt,trim,work,slim):
    f=.88 if slim else 1
    contour=[(9,0,11,14,.65),(10,0,11.6,15.1,.8),(11,1,12.3,15.6,1),(12,1,12.8,16,.6),
             (14,1,14.3,17.9,.86),(16,1,13.9,17.4,1),(18,1,13.35,16.9,.77),
             (20,1,13.8,17,1),(24,.6,13.25,16.9,.95),(29,0,12.9,17.6,1),
             (35,.2,13.6,18.3,1),(40,.6,13.6,19.6,1),(44,.45,12.9,21,.95),
             (48,0,11.8,21.4,.93),(51,0,10.3,20.5,.88),(53,0,9.6,17.8,.88),
             (55,0,8.65,13.3,.81),(57,1,7.4,8.25,.7)]
    shape=[((x,0,z),a*f,b*f,k) for z,x,a,b,k in contour]
    m.section(shape,shirt,32,X,.64,True)
    # Belt and belt loops.
    m.section([((0,0,z),13.2,17.2) for z in (7,10.8)],leather,32,flat=True)
    m.oval((13.42,0,8.9),(.56,3.17,1.98),silver)
    m.oval((13.89,0,8.9),(.24,2.31,1.26),coal)
    for j in [-2.7,-1.7,-.6,.6,1.7,2.7]:
        m.tube([(13.34*cos(j),17.26*sin(j),z) for z in (6.4,11)],.72,trim)
    if work:
        for h in [22,28]:
            m.section([((.8,0,z),14.42*f,17.91*f) for z in (h,h+3)],silver,32,flat=True)
        for s in [-1,1]:
            m.tube([(11.5*f,10*s,30),(12.25*f,10*s,40),(9.45*f,10*s,49),(3,10*s,54),(-6,10*s,52),(-11.2*f,10*s,40),(-10.6*f,10*s,29)],1.25,white)
    # Placket, buttons and two folded collar points.
    edge=tint(shirt,.62)
    m.section([((1,0,54),8.02,8.92),((1,0,59),7.44,7.87)],edge,22,flat=True)
    m.tube([(x*f,0,z) for x,z in [(14.2,40),(13.46,44),(11.93,48),(9.8,53),(8,55)]],1.03,edge)
    for x,z in [(14.8,41),(13.86,45),(11.94,49)]:
        m.oval((x*f+.35,0,z),(.24,.43,.43),white,8)
    for s in [-1,1]:
        m.section([((1,7*s,58),4.5,1.03),((7,6.48*s,54.4),4,2.46),((10.15*f,6.25*s,51.2),2.98,2.55),((12.3*f,6.6*s,48.1),.44,.36)],tint(shirt,1.19),12,Y)
    if not work:
        # Embroidered breast emblem.
        m.oval((12.85*f,8.46*f,42.1),(.51,1.39,.81),white,10,rot(16,Z))

def legs(m,hip,seat,stance,pants,work,slim):
    for s in (-1,1):
        top=hip+Y*s*9.1
        if seat:
            knee=hip+V((38,13*s,-7))
            ankle=hip+V((54,12*s,-31 if hip.x>-10 else -43.5))
        else:
            knee=V((7 if stance else 1,15*s,49))
            ankle=V((0,(20 if stance else 15)*s,8.6))
        f=.9 if slim else 1
        # Tailored trousers, easing around bent knees and pooling at the shoe.
        rings=[]
        for a,b,profile in [(top,knee,[(-.18,6,.68),(-.08,10,.8),(.12,10.7,.94),(.36,10,1),(.65,8.7,1),(.84,8.1,.95),(.91,8.6,.79),(1,8,1)]),
                            (knee,ankle,[(.1,7.3,.94),(.15,7.68,.74),(.22,7.56,1),(.37,7.74,1),(.61,6.84,.98),(.76,6.5,.91),(.83,6.88,.77),(.92,6.62,1),(.96,7.22,.72),(1.05,6.65,1)])]:
            for t,r,k in profile:
                rings.append((a.lerp(b,t),r*f,r*.92*f,k))
        m.section(rings,pants,18,Y,.84)
        # Outer seam follows the leg instead of crossing a bent knee.
        seam=[p+Y*(s*b*.998) for p,a,b,k in rings[2:]]
        m.tube(seam,.14,tint(pants,.56),5)
        if work:
            m.oval(top.lerp(knee,.48)+Y*8.23*s,(6.81,2.22,8.34),tint(pants,1.23))
        foot=ankle-Z*8.6
        m.place(foot,rot(s*(6 if seat else 11),Z))
        upper=leather if work else white
        m.section([((x,0,z),a,b,k) for x,z,a,b,k in [(6,0,13.9,5.33,.46),(6,1.2,14.32,5.76,.7),(6,2.6,14.28,5.8,1),(6,3.1,14.02,5.64,.92)]],coal if work else silver,22,flat=True)
        m.section([((x,0,z),a,b,k) for x,z,a,b,k in [(6,2.85,14,5.61,.66),(6,4.2,13.72,5.58,.97),(5.6,5.7,13.23,5.41,1),(2.1,7.4,9.6,5.1,.9),(.6,10,7.42,5.06,.72),(0,11.3,6.4,4.6,.64)]],upper,22,flat=True)
        for j in range(4):
            m.tube([(6+j*1.62,k,9.93-j*.62-abs(k)*.24) for k in [-3,0,3]],.24,white if not work else coal)
        for side in [-1,1]:
            m.tube([(-4,4.3*side,4.7),(2,5.3*side,4.5),(7,5.34*side,5.76)],.64,navy)
        m.place()

def arm(m,shoulder,elbow,hand,s,skin,shirt,glove):
    def along(t): return shoulder.lerp(elbow,t)
    # End the sleeve with a separate sewn cuff.
    m.section([(along(t),r,r*.96,k) for t,r,k in [(-.18,3,.93),(-.09,6.4,.95),(.07,7.48,1),(.21,7.3,1),(.33,6.97,.86),(.45,7.1,.97),(.56,6.8,1),(.63,6.66,.78),(.67,6.88,1)]],shirt,18,Y,.6)
    m.section([(along(t),6.95,6.74) for t in [.629,.657]],tint(shirt,.47),18,Y)
    wrist=hand+(elbow-hand).normalized()*6.4
    rings=[(along(t),r,r*.98,k) for t,r,k in [(.48,5,.58),(.66,5,.63),(.71,4.94,.89),(.83,4.29,.94),(.94,3.87,1),(1,3.76,.92)]]
    rings.extend([(elbow.lerp(wrist,t),r,r*.85,k) for t,r,k in [(.12,4.28,.93),(.26,4.51,1),(.4,4.28,1),(.58,3.72,.99),(.8,3.08,1),(.95,2.82,.93),(1.08,2.73,.84)]])
    m.section(rings,skin,16,Y)
    c=white if glove else skin
    fwd=(hand-wrist).normalized()
    side=fwd.cross(Y).normalized()
    up=side.cross(fwd)
    basis=Matrix((fwd,up,side)).transposed()
    m.place(hand,basis)
    if glove:
        m.section([((x,0,0),a,b,k) for x,a,b,k in [(-9.6,3.55,3.4,.9),(-8.7,3.65,3.4,.73),(-6.1,3.55,3.1,1),(-5.8,3.1,2.9,.75)]],white,16,Y)
    m.section([((x,s*y,0),a,b,k) for x,y,a,b,k in [(-8,0,2.93,2.41,.84),(-6,0,2.92,2.27,1),(-3,0,2.57,3.52,1),(.1,0,2.46,4.1,1),(1.4,-.08,1.95,3.64,.86)]],c,14,Y)
    for j in range(4):
        h=(j-1.5)*1.87
        m.section([((x,s*y,h),r,r*.93,k) for x,y,r,k in [(-.84,.31,1.15,.91),(1.72,.16,1.08,1),(3.18,-1.33,1.04,.93),(3.33,-3.44,.97,.85),(1.38,-4.21,.78,.8)]],c,9,Z)
    m.section([((-4,-s*1.31,-1.56),1.55,1.67),((-2,-s*2.64,-2.98),1.44,1.3),((1.57,-s*2.91,-3.7),1.1,1.18)],c,9,Z)
    m.place()

def person(role,key,shirt,cap,pants,skin):
    m=Shape()
    work=role in ('Service','Keeper','Mower')
    seat=role in ('Service','Marshal','Driver','Passenger','Mower')
    stance=role=='Address'
    slim=key=='f'
    mower=role=='Mower'
    lean=26 if stance else 4 if seat else 0
    hip=V((-8 if stance else 0,0,88 if stance else 93))
    if seat:
        hip=V((-4,0,88) if mower else (-36, -27 if role=='Passenger' else 27,84))
    basis=rot(lean,Y)
    if slim:
        basis=basis@Matrix.Diagonal((1,1,.942))
    m.place(hip,basis)
    m.oval((0,0,2),(12.4,16.7,12.9),pants,22)
    polo(m,shirt,pants,work,slim)
    neck=hip+basis@V((1,0,55))
    centre=neck+basis@V((4,0,16))
    tilt=40 if stance else 18 if role=='Keeper' else 4 if mower else 0
    m.tube([(1,0,51),(2,0,60),(4,0,65)],5.76 if slim else 6.56,skin,18)
    # Standing golfers can look up independently of their address pose.
    pivot=neck+Z*5
    head=Shape() if role in ('Address','Partner') else None
    face=head or m
    face.place(centre-pivot if head else centre,rot(-14 if role=='Passenger' else 0,Z)@rot(tilt,Y))
    portrait(face,key,skin,cap)
    m.place()
    legs(m,hip,seat,stance,pants,work,slim)
    for s in (-1,1):
        root=hip+basis@V((0,(17 if slim else 19)*s,46))
        if role=='Passenger':
            joint=hip+V((16,s*20,17))
            grip=hip+V((35,s*11,2))
        elif seat:
            joint=hip+V((23 if not mower else 14,s*20,20))
            grip=V((44,16*s,111) if mower else (24,27+16*s,102))
        elif role=='Keeper':
            joint=V((7,s*21,109))
            grip=V((34,s*11,117))
        elif stance:
            joint=V((22,s*13,102))
            grip=V((35+s*1.6,s*2.41,77-s*4))
        else:
            joint=V((8,s*21,107))
            grip=V((36,s*2.35,86-s*4))
        arm(m,root,joint,grip,s,skin,green if work else shirt,not work and s==1 and not seat)
    if not seat and not work:
        grip=V((35,0,77) if stance else (36,0,86))
        club=V((82,0,2.81) if stance else (43,0,2.81))
        axis=(grip-club).normalized()
        m.tube([club,grip],.59,silver)
        m.tube([grip-axis*14,grip+axis*13],1.47,coal,12)
        m.oval(club+Y*3,(2.46,5.43,2.12),coal,16)
        if stance: m.oval(club+X*4+Y*3-Z*.68,(2.13,2.13,2.13),white)
    if role=='Keeper':
        m.oval((35,0,118),(6.94,12.5,1.05),coal,18,rot(-15,Y))
    return m,head,pivot

def build(name,shape):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata([p*.01 for p in shape.xyz],[],shape.faces)
    mesh.update()
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj
    obj.select_set(True)
    # Reconcile the winding of the cap bill and its edges.
    import bmesh
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    assert len(mesh.vertices)==len(shape.colors)
    mesh.polygons.foreach_set("use_smooth",[True]*len(mesh.polygons))
    # Bake short-range occlusion into the same linear vertex colours the
    # runtime scenery material uses. Keep the game's directional light live.
    mesh.calc_loop_triangles()
    tree=BVHTree.FromPolygons([v.co for v in mesh.vertices],[f.vertices[:] for f in mesh.loop_triangles],all_triangles=True)
    layer=mesh.color_attributes.new(name='Fabric',type='FLOAT_COLOR',domain='POINT')
    rays=[V((cos(j*2.4),sin(j*2.4),(j-5.5)/4)).normalized() for j in range(12)]
    samples=[(v.co.copy(),v.normal.copy()) for v in mesh.vertices]
    for index,(point,normal) in enumerate(samples):
        start=point+normal*.001
        shade=0.
        for ray in rays:
            if normal.dot(ray)<.12: continue
            hit=tree.ray_cast(start,ray,.119)[3]
            if hit is not None: shade+=1-hit/.119
        layer.data[index].color=(*tint(shape.colors[index],max(.32,1-.108*shade)),1)
    mesh.materials.append(material)
    assert all(math.isfinite(p.length) for p in shape.xyz),name
    bpy.ops.export_scene.gltf(filepath=str(OUT/(name+'.glb')),export_format='GLB',
        use_selection=True,export_materials='NONE',export_vertex_color='ACTIVE',
        export_all_vertex_colors=True,export_yup=True,export_texcoords=False,export_normals=True)
    obj.select_set(False)
    print(name,len(mesh.vertices),len(mesh.loop_triangles))
    return obj

material=bpy.data.materials.new("Course uniforms")
material.use_nodes=True
nodes=material.node_tree.nodes
vc=nodes.new('ShaderNodeVertexColor')
vc.layer_name='Fabric'
material.node_tree.links.new(vc.outputs['Color'],nodes.get('Principled BSDF').inputs['Base Color'])
sand=(.35,.266,.172)
tan=(.419,.179,.092)
warm=(.315,.119,.05)
dark=(.146,.056,.027)
gold=(.74,.327,.007)
cast=[
    ('Marshal','w',navy,white,sand,tan),
    ('Driver','m',(.018,.145,.226),white,sand,warm),
    ('Passenger','f',(.454,.048,.068),navy,navy,tan),
    ('Service','a',gold,green,navy,dark),
    ('Mower','m',gold,green,coal,warm),
    ('Keeper','w',gold,green,navy,tan),
    ('Address','a',(.015,.14,.222),white,navy,dark),
    ('Partner','m',(.36,.038,.033),navy,sand,tan)]
for i,params in enumerate(cast):
    body,head,pivot=person(*params)
    character=build(params[0],body)
    if head:
        look=build(params[0]+'Head',head)
        look.parent=character
        look.location=pivot*.01
        print(params[0],"neck pivot cm",pivot)
    character.location.y=(i-3.5)*1.32
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':
        area.spaces.active.shading.color_type='VERTEX'
        area.spaces.active.region_3d.view_location=V((0,0,.97))
        area.spaces.active.region_3d.view_distance=6
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(HERE/'CoursePeople.blend'),compress=True)

