# The driving range's bays (OTGRange.cpp), in build_furniture.py's own names. +X is down the range, the ball at 0, 0; a bay every
# 4 m across. The mats' tops are 15 mm up, where the ball's tee stands.
def bay():
    bx = (2.95, 3.985, .16); rbox('concrete', bx, (-.45, 0, .008 - .08), r=.008)
    rbox('dark', (.006, 3.98, .002), (-1.05, 0, .0075), r=0)                                        # a joint sawn across it
    rbox('rubber', (1.60, 2.90, .012), (0, 0, .006), r=.005, n=3)
    for y, w, m in ((0, .80, 'turf'), (.925, .99, 'turfdark'), (-.925, .99, 'turfdark')): rbox(m, (1.50, w, .012), (0, y, .0090), r=.004, n=3)
    for y in (-.235, .235): rbox('turfwhite', (1.42, .016, .002), (0, y, .0148), r=0)
    for y in (-1, 1):                                                                                      # where to stand: feet lines, lighter
        for x in (-.26, .26): rbox('turf', (.010, .36, .002), (x, y * .80, .0148), r=0)
    lathe('rubber', [(.0085, .0148), (.0085, .0172), (.020, .0168), (.026, .0155), (.027, .0148)], None, 28)      # round the tee
    for x in (-.22, -.44): lathe('rubber', [(0, .0155), (.006, .0155), (.018, .0164), (.021, .0148)], at((x, 0, 0)), 20)      # the other tees' holes
    for y in (-1.38, 1.38):
        for x in (-.70, .70): lathe('steel', [(.010, .0120), (.010, .0135), (.006, .0140), (0, .0140)], at((x, y, 0)), 12)
    rbox('enamel', (.11, .62, .022), (.90, 0, .016), r=.007, n=3); text('cream', 'BIG SPLASH', .040, (0, 0, 0), .0025, .024, 1.25, Matrix.Translation((.895, 0, .0268)) @ Matrix.Rotation(-math.pi / 2, 4, 'Y') @ Matrix.Rotation(math.pi, 4, 'X'))      # a name strip along the front, read from behind
def divider():
    """the wall between two bays, at y = 0, the Big Splash Golf logo big on both sides; its number plate faces back"""
    for x in (-1.52, .78):
        rbox('enamel', (.070, .070, 1.30), (x, 0, .47), r=.010); rbox('bronze', (.080, .080, .014), (x, 0, 1.126), r=.004); rbox('bronze', (.074, .074, .022), (x, 0, 1.142), r=.003, taper=(.12, .12)); rbox('iron', (.15, .15, .012), (x, 0, .012), r=.004)
        for a in (-.055, .055):
            for b in (-.055, .055): lathe('steel', [(.008, .018), (.008, .024), (0, .026)], at((x + a, b, 0)), 6)
    for k in range(7): rbox('timber', (2.24, .026, .125), (-.37, 0, .155 + .136 * k), r=.007)
    rbox('timber', (2.24, .062, .030), (-.37, 0, 1.055), r=.008, n=3); rbox('timber', (2.24, .050, .024), (-.37, 0, .078), r=.006)
    rbox('bronze', (.008, .196, .196), (-1.563, 0, .960), r=.003); rbox('enamel', (.008, .180, .180), (-1.567, 0, .960), r=.003)
    for s in (-1, 1):
        T = Matrix.Translation((-.37, 0, .565)) @ Matrix.Rotation(s * math.pi / 2, 4, 'Z'); w, h = .97, .405
        for m, d, x in (('bronze', 0, .026), ('enamel', .014, .030)): slab(m, [((w - d) * a, (h - d) * b) for a, b in ((-1, -.94), (-.975, -1), (.975, -1), (1, -.94), (1, .94), (.975, 1), (-.975, 1), (-1, .94))], .012, x, .003, T)
        badge((.036, -.555, 0), .335, T)
        for t, z in (('BIG', .225), ('SPLASH', 0), ('GOLF', -.225)): text('cream', t, .150, (.029, .365, z), .012, .024, 1.08, T)
def ball(m, p, r=.02135):
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=3 if Q > .7 and p[2] > .16 else 2 if Q > .3 else 1, radius=r); add_bm(m, bm, at(p), 180)
def basket():
    """a wire basket of range balls"""
    n = seg(26, 9); rr = lambda z: .105 + .045 * z / .22
    for z, r in ((.012, .0035), (.075, .0022), (.135, .0022), (.215, .0045)): tube('steel', [(rr(z) * math.cos(a), rr(z) * math.sin(a), z) for a in np.linspace(0, 2 * math.pi, seg(36, 10), endpoint=False)], r, 6, closed=True, up=(0, 0, 1))
    for k in range(n): a = k / n * 2 * math.pi; tube('steel', [(rr(z) * math.cos(a), rr(z) * math.sin(a), z) for z in (.012, .215)], .0019 if Q > .3 else .004, 5, up=(-math.sin(a), math.cos(a), 0))
    lathe('dark', [(0, .008), (.106, .008)], None, 24); tube('steel', [(0, .151 * math.cos(a), .215 + .155 * math.sin(a)) for a in np.linspace(0, math.pi, seg(18, 6))], .0042, 7, up=(1, 0, 0)); tube('rubber', [(0, .151 * math.cos(a), .215 + .155 * math.sin(a)) for a in np.linspace(1.2, 1.94, 6)], .010, 8, up=(1, 0, 0))
    R = np.random.RandomState(3); P = []; r = .0216
    for z in np.arange(.030, .235, .0345):                                                                 # poured in: each layer a ring and what's in it
        lim = rr(min(z, .215)) - r - .003 if z < .20 else .085; j = 0
        while lim - j * .0435 > -.01:
            q = max(0, lim - j * .0435); m = max(1, int(2 * math.pi * q / .0440)) if q > .018 else 1; o = R.uniform(0, 6)
            for k in range(m): P.append((q * math.cos(o + 2 * math.pi * k / m), q * math.sin(o + 2 * math.pi * k / m), z + R.uniform(-.004, .004), j))
            j += 1
    for x, y, z, j in P:
        if j == 0 or z > .16: ball('ballyellow' if R.rand() < .3 else 'ball', (x, y, z))
    for x, y in ((.26, .10), (.19, .19), (.31, -.05)): ball('ball', (x, y, .0215))
def bag():
    """a stand bag on its legs, leaning back"""
    L = at((0, 0, .02), (0, -.30, 0)); lathe('rubber', [(0, 0), (.115, 0), (.125, .02), (.122, .05)], L, 28); lathe('navy', [(.118, .05), (.112, .25), (.114, .55), (.122, .80)], L, 28); lathe('white', [(.122, .80), (.131, .815), (.133, .855), (.128, .875), (.116, .876), (.110, .84)], L, 28); lathe('dark', [(0, .845), (.114, .845)], L, 24)
    def box(m, sz, p, r=.028): rbox(m, sz, L @ Vector(p), L.to_euler(), r, 3)
    box('navy', (.075, .170, .32), (.112, 0, .24)); box('navy', (.060, .150, .18), (.112, 0, .54)); box('white', (.012, .10, .012), (.150, 0, .615), .004); box('navy', (.15, .055, .40), (.01, .112, .30)); box('navy', (.15, .055, .40), (.01, -.112, .30)); badge((.1425, 0, .53), .040, L)
    for y in (-1, 1): tube('steel', [L @ Vector((-.09, y * .05, .78)), (-.46, y * .24, .008)], .0085, 8); lathe('rubber', [(.014, -.002), (.018, .004), (.013, .020), (0, .022)], at((-.46, y * .24, 0)), 10)
    tube('rubber', [L @ Vector(p) for p in bend([(.03, -.12, .74), (.02, -.185, .62), (.02, -.20, .46), (.03, -.13, .30)], 5)], .007, wide=.045)
    R = np.random.RandomState(8)
    for k in range(11):
        gx, gy = (k % 3 - 1) * .062, (k // 3 - 1.5) * .050; hd = 1.0 + .04 * (k < 3) + R.uniform(0, .05); e = L @ Vector((gx * 1.15, gy * 1.15, hd)); tube('chrome', [L @ Vector((gx, gy, .84)), e], .0048 if Q > .3 else .008, 6)
        F = Matrix.Translation(e) @ Euler((0, -.30, R.uniform(-.8, .8))).to_matrix().to_4x4()
        if k < 3:
            bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=seg(18, 8), v_segments=seg(12, 5), radius=1); add_bm(('rubber', 'white', 'navy')[k], bm, F @ Matrix.Translation((0, .025, .02)) @ Matrix.Diagonal((.036, .055, .062, 1)), 60)
        else: rbox('chrome', (.012, .076, .044), F @ Vector((0, .026, .006)), F.to_euler(), .005, 2, taper=(.6, .8))
def board():
    """a distance board, big enough to read from the tee; faces +X, its colour the target's"""
    for y in (-1.30, 1.30):
        rbox('timber', (.15, .15, 3.0), (-.06, y, .98), r=.014); rbox('bronze', (.17, .17, .02), (-.06, y, 2.49), r=.005); rbox('bronze', (.165, .165, .045), (-.06, y, 2.52), r=.004, taper=(.1, .1))
    P = [(-1.62, .92), (1.62, .92), (1.62, 2.34), (-1.62, 2.34)]; slab('timber', P, -.02, .035, .012); I = [(-1.52, 1.02), (1.52, 1.02), (1.52, 2.24), (-1.52, 2.24)]; slab('enamel', I, .030, .046, .006); tube('bronze', [(.047, y, z) for a, b in zip(I, I[1:] + I[:1]) for y, z in [((a[0] + (b[0] - a[0]) * t), a[1] + (b[1] - a[1]) * t) for t in (.004, .996)]], .012, 6, closed=True, up=(1, 0, 0))
PIECES = {'RangeBay': bay, 'RangeDivider': divider, 'RangeBasket': basket, 'RangeBag': bag, 'RangeBoard': board}
PLACES = {'RangeBay': (0, 0, 0), 'RangeDivider': (0, 2, 0), 'RangeBasket': (.25, -1.70, .008), 'RangeBag': (-1.15, 1.62, .008), 'RangeBoard': (14, 4.5, 0)}
COPIES = [('RangeBay', (0, -4, 0)), ('RangeBay', (0, 4, 0)), ('RangeDivider', (0, -2, 0)), ('RangeDivider', (0, -6, 0)), ('RangeDivider', (0, 6, 0)), ('RangeBasket', (.25, -5.7, .008), 1.), ('RangeBasket', (.25, 2.3, .008), 2.)]
NUMBERS = [(7, math.pi, -1.571, 2, .960, .11), (8, math.pi, -1.571, -2, .960, .11)]
VIEWS = {'wall': ((.35, -.9, 1.15), (-.40, 2, .55), 32), 'behind': ((-4.4, .3, 1.75), (2.5, 0, .35), 32), 'mat': ((-1.5, -1.5, 1.35), (.05, 0, 0), 38), 'low': ((-1.05, -.5, .30), (0, 0, .02), 40), 'basket': ((-.45, -1.05, .55), (.25, -1.70, .13), 55), 'bag': ((.9, .3, 1.0), (-1.1, 1.65, .45), 50), 'plate': ((-2.7, 1.55, 1.0), (-1.2, 2, .6), 55), 'board': ((9, 3.5, 1.7), (14, 4.5, 1.6), 40), 'line': ((-5, -7.5, 3.0), (0, 0, .2), 32)}
VIEWS['board'] = ((20, 3.4, 1.7), (14, 4.5, 1.6), 45)
