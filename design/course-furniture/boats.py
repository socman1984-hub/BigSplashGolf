# Sink the boats. Loaded by build_furniture.py --set boats. The order is the lane
# order in AOTGRangeTargets::Respawn. One metre long, bow +X, waterline Z=0.
# Keep mast, boom and beam within the game's existing hit volumes.
# From design/course-furniture, with a separate output directory for the boats:
# blender -b --factory-startup -P build_furniture.py -- <work> --set boats --save boats.blend --shots fleet
# blender -b --factory-startup -P build_furniture.py -- <work> --set boats --game <work>/FBX
# Run unreal/make_furniture.py in Unreal with OTG_FURNITURE=<work>/FBX. The
# boat-only import reuses the base furniture material and creates SM_BS_Boat0..4.
from math import sin, cos, pi, sqrt

mat('porcelain', (.52, .53, .49), .28, coat=.45)
mat('ink', (.005, .014, .039), .28, coat=.5)
mat('teak', (.28, .108, .034), .48)
mat('canvas', (.59, .56, .48), .84)
mat('stitch', (.34, .33, .28), .86)
mat('smoke', (.008, .035, .060), .10, .31, coat=.65)
mat('rope', (.044, .061, .073), .56)
mat('lifering', (.79, .056, .004), .44)
# Hull, sail and second stripe. Distinct from either side even when boats overlap.
FLEET = [
    ((.62, .018, .009), (.75, .022, .011), (.95, .265, .006)),
    ((.008, .052, .30), (.008, .120, .59), (.005, .48, .70)),
    ((.006, .026, .075), (.005, .29, .28), (.018, .64, .46)),
    ((.72, .24, .004), (.92, .37, .007), (.85, .048, .006)),
    ((.13, .012, .23), (.30, .02, .47), (.79, .037, .239)),
]
for lane, colors in enumerate(FLEET):
    mat(f'gelcoat{lane}', colors[0], .24, coat=.6)
    mat(f'cloth{lane}', colors[1], .8)
    mat(f'flash{lane}', colors[2], .8)


def patch(material, surface, uv, faces, reverse=False, tint=1.):
    """A patch on a parametric surface. Neighbouring colours share the same normals."""
    points, normals = [], []
    for u, v in uv:
        p = Vector(surface(u, v))
        a = Vector(surface(u + .0001, v)) - Vector(surface(u - .0001, v))
        b = Vector(surface(u, v + .0001)) - Vector(surface(u, v - .0001))
        n = a.cross(b).normalized()
        points.append(p[:])
        normals.append((-n if reverse else n)[:])
    add(material, points, normals, [f[::-1] for f in faces] if reverse else faces, uv, tint)


def strip(material, surface, lower, upper, reverse=False, tint=1.):
    n = len(lower)
    patch(material, surface, lower + upper,
          [(k, k+1, k+1+n, k+n) for k in range(n-1)], reverse, tint)


def hull(size, paint, flash):
    beam = (.161, .145, .152)[size]
    sheer = (.084, .094, .11)[size]

    def rim(x):
        return sheer + .026 * (x + .24)**2 + .009 * sin(pi * (x - .07))**2 + .018 * x

    def half(x):
        t = x + .5
        return beam * (1 - abs(t)**2.7) * (.78 + .45*sin(pi*t*.89)) + .001

    # Keel, rounded bilge, boot stripe, topsides and sheer stripe, ending in a teak cap.
    xs = list(np.linspace(-.5, .5, seg(36, 12)+1))
    def skin(x, row):
        h = rim(x)
        z = (-.079 + .17*x*x, -.051 + .12*x*x, -.016, .008, .021,
             h-.024, h-.016, h-.005, h)[row]
        width = (0, .52, .76, .86, .9, .98, .994, 1, .997)[row]
        return (x*(1 - max(0, h-z)*.58), half(x)*width, z)

    for side in [-1, 1]:
        def section(x, row):
            i = max(0, min(7, int(row)))
            p = Vector(skin(x, i)).lerp(Vector(skin(x, i+1)), row-i)
            return (p.x, side*p.y, p.z)

        for j, m in enumerate(['ink', 'ink', 'ink', 'porcelain', paint, flash, paint, 'teak']):
            strip(m, section, [(x,j) for x in xs], [(x,j+1) for x in xs], side > 0)
        # Close the transom and the fine stem.
        for x in [-.5, .5]:
            ring = [(x, 0, rim(x))] + [section(x,j) for j in range(9)]
            normal = (2*x,0,0)
            faces = [(0, j, j+1) if side*x > 0 else (0, j+1, j) for j in range(1,9)]
            add(paint, ring, [normal]*10, faces, [(y,z) for _,y,z in ring])
        if Q > .2:
            tube('teak', [section(x,8) for x in xs], .004, 8)

    def deck(x, t):
        return x, t*half(x)*.997, rim(x) + .004*(1-t*t)
    for a,b in [(-1, -.72), (-.72, .72), (.72, 1)]:
        strip('porcelain', deck, [(x,a) for x in xs], [(x,b) for x in xs])

    # Coamings, slatted cockpit sole, thwart or twin benches and tiller.
    end = (.11, .005, -.205)[size]
    length = end + .435
    z = sheer + .017
    mid = (end-.435)/2
    rbox('ink', (length,.207,.025), (mid,0,z-.012), r=.01)
    boards = 9 if Q > .3 else 1
    for i in range(boards):
        rbox('teak',(length-.018,.18/boards-.0015,.006),
             (mid, (i+.5)*.18/boards-.09, z),r=0)
    for side in [-1, 1]:
        rbox('porcelain', (length, .037, .039), (mid,side*.105,z-.002), r=.01)
        rbox('teak', (length, .033, .007), (mid,side*.105,z+.018), r=.003)
    if not size:
        rbox('teak', (.073,.23,.014), (-.11,0,z+.025), r=.004)
    if Q > .2:
        tube('teak', [(-.49,0,z-.012),(-.438,0,z+.032),(-.285,.024,z+.038)], .006)
        for side in [-1, 1]:
            lathe('steel', [(0,0),(.015,0),(.012,.008),(.008,.011),(.011,.02),(0,.02)],
                  at((end-.02,side*.104,z+.021)), 12)

    if size:
        # Lifelines and the pulpit rise with the sheer.
        for side in [-1,1]:
            line = []
            for x in [-.455,-.285,-.074,.141,.312,.42,.492]:
                p = (x,side*half(x)*.943,rim(x))
                q = (x, p[1], p[2]+(.061 if size==2 else .041))
                line.append(q)
                if Q > .2:
                    tube('steel',[p,q],.0025,7)
            if Q > .2:
                tube('steel',line,.0017,6)
                tube('steel',[line[-2],line[-1],(line[-1][0],0,line[-1][2])],.003,6)
            # White fenders at the gunwale with navy ends.
            if Q > .3:
                for x in [-.285, -.074]:
                    y = side*(half(x)+.011)
                    tube('rope',[(x,side*half(x)*.943,rim(x)+.04),(x,y,rim(x))],.0015,5)
                    lathe('porcelain',[(0,-.031),(.009,-.029),(.012,-.022),(.012,.022),(.009,.029),(0,.031)],
                          at((x,y,rim(x)-.013)), 10)
                    for dz in [-.03,.023]:
                        tube('ink',[(x,y,rim(x)-.013+dz),(x,y,rim(x)-.007+dz)],.009,8)
    if size == 2:
        # Sloped cabin with wraparound glazing, visor, skylight and handrails.
        for m, width, height, level, length in [
                ('porcelain',.236,.043,.143,.406), ('smoke',.218,.045,.181,.353),
                ('porcelain',.226,.014,.206,.346)]:
            rbox(m,(length,width,height),(-.009,0,level),r=.011,taper=(.91,.92))
        rbox('smoke',(.086,.093,.008),(-.04,0,.215),r=.004)
        for side in [-1,1]:
            for x in [-.105,-.022,.075]:
                tube('porcelain',[(x,side*.110,.16),(x-.014,side*.101,.204)],.006,7)
            tube('teak',[(-.152,side*.089,.208),(-.138,side*.089,.226),
                         (.092,side*.089,.226),(.111,side*.089,.208)],.0038,8)
            if Q > .2:
                center = Vector((-.361,side*.158,.144))
                for j in range(12):
                    ring = [center+Vector((.041*cos(a),0,.041*sin(a)))
                            for a in np.linspace(j*pi/6,(j+1)*pi/6,4)]
                    tube('porcelain' if j%3==0 else 'lifering',ring,.010,8)
    return rim


def sail(size, cloth, flash, jib=False):
    mast, top = [(.20, 1.20), (.06, 1.25), (.06, 1.15)][size]
    foot = (.21, .218, .263)[size]
    reach = .62 if not size else .46

    def sheet(u,v):
        # A rounded roach and a little twist towards the head. Both skins are
        # exported, since the range material culls back faces.
        if jib:
            x = .469 - (.469-mast)*v - (.374*(1-v)+.009)*u
            z = .159 + (top-.28)*v + .047*u*(1-v)
        else:
            x = mast-.009 - u*((reach-.061)*(1-v)+.048+.051*sin(pi*v))
            z = foot + (top-.06-foot)*v + .027*u*(1-v)
        y = (.044*u + .053*sin(pi*u)*(1.12-.28*u))*max(0,1-v)**1.1 + .003*u
        return x,y,z

    count = seg(16, 5)
    us = list(np.linspace(0, 1, count+1))
    # The target is sewn into the main. Concentric loops terminate on the same
    # boundary as the surrounding panels, avoiding a floating decal at low LOD.
    for back in [False, True]:
        def skin(u,v):
            x,y,z = sheet(u,v)
            return x, y + (-.0006 if back else .0006), z
        reverse = back
        def row(v, slope=0):
            return [(u, v + slope*u) for u in us]
        if jib:
            bands = [(0,0,'ink'),(.023,0,flash),(.102,.043,'canvas'),(.285,.06,'canvas'),
                     (.46,.074,'canvas'),(.62,.065,cloth),(.737,.043,flash),(.80,.037,'canvas'),(1,0,None)]
        else:
            bands = [(0,0,'ink'),(.044,0,flash),(.078,0,cloth),(.119,0,'target'),(.49,0,cloth),
                     (.52,.107,flash),(.579,.106,'canvas'),(.608,.104,'ink'),(.664,.099,'canvas'),
                     (.781,.066,'canvas'),(.913,.025,cloth),(1,0,None)]
        for j, ((v,slope,m),(w,sl,_)) in enumerate(zip(bands,bands[1:])):
            a,b = row(v,slope),row(w,sl)
            if m != 'target':
                strip(m,skin,a,b,reverse,.94 if j%2 else 1.)
                continue
            vs = np.linspace(v,w,count+1)
            boundary = a[:-1]+[(1,t) for t in vs[:-1]]+b[:0:-1]+[(0,t) for t in vs[:0:-1]]
            cx, cy = .465, .303
            rx = .294
            ry = .136 if not size else (.103 if size == 1 else .12)
            # Compensate for the narrowing sail to keep the mark round.
            def target_point(u,v,r):
                dy = (v-cy)/ry
                dx = (u-cx-.48*(v-cy))/rx
                scale = r / math.hypot(dx,dy)
                return cx+(dx*rx+dy*.48*ry)*scale, cy+dy*ry*scale

            for r,m in [(1.20,cloth),(1.07,'ink'),(.84,'canvas'),(.52,cloth),(.31,'canvas')]:
                ring = [target_point(u,t,r) for u,t in boundary]
                strip(m,skin,boundary+boundary[:1],ring+ring[:1],reverse)
                boundary = ring
            n = len(boundary)
            patch('lifering',skin,boundary+[(cx,cy)],[(i,(i+1)%n,n) for i in range(n)],reverse)

    if Q > .2:
        for u in [0,1]:
            tube('rope',[sheet(u,t) for t in np.linspace(0,1,13)],.0019,6)
        for v in ([.285,.46] if jib else [.781,.913]):
            tube('stitch',[sheet(u,v+(.06 if jib else .04)*u) for u in us],.0013,5)
    if not jib:
        tube('ink',[(mast,0,foot-.008),(-reach+mast,.047,foot+.019)],.0065,12)


def boat(lane):
    size = lane % 3
    paint, cloth, flash = f'gelcoat{lane}', f'cloth{lane}', f'flash{lane}'
    rim = hull(size,paint,flash)
    mast, top = [(.20, 1.20), (.06, 1.25), (.06, 1.15)][size]
    tube('steel',[(mast,0,rim(mast)),(mast,0,top)],.008,14)
    tube('ink',[(mast,0,top-.06),(mast,0,top+.003)],.009,10)
    sail(size,cloth,flash)
    if size:
        sail(size,cloth,flash,True)
        tube('rope',[(.473,0,rim(.473)),(mast,0,top-.12)],.002,6)
    if Q > .2:
        for side in [-1,1]:
            x = mast-.054
            shroud = (x,side*.149,rim(x))
            end = (mast-.017,side*.101,top*.57)
            tube('steel',[(mast,0,top*.57),end],.0034,7)
            tube('rope',[shroud,end,(mast,0,top-.09)],.0015,6)
        tube('rope',[(-.47,0,rim(-.47)), (mast-(.46 if size else .62),.047,
                                            (.21,.218,.263)[size]+.019)],.0025,6)

    # A rippling masthead pennant, clear of the yardage marker.
    def flag(u,v):
        return mast-.146*u,.016*sin(7*u),top-.006-.046*(1-.94*u)*v-.017*u
    for back in [False,True]:
        for start,end,m in [(0,.32,flash),(.32,1,cloth)]:
            ts = np.linspace(start,end,seg(8,3))
            strip(m,flag,[(t,0) for t in ts],[(t,1) for t in ts],back)


PIECES = {f'Boat{i}': (lambda i=i: boat(i)) for i in range(5)}
PLACES = {name: ((i-2)*1.16,0,0) for i,name in enumerate(PIECES)}
NUMBERS = []
VIEWS = {'fleet': ((.8,-7.6,1.97),(0,0,.56),45),
         'cruiser': ((1.07,-2.12,1.05),(0,0,.54),45)}
