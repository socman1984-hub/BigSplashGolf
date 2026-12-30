# The putt-putt's things (OTGMiniGolfBuild.cpp), in build_furniture.py's own names: +X is a piece's front, towards the player on
# the tee; metres; the felt (or lawn) at 0. What the ball meets keeps its size: OTGMiniGolfLayout.h.
def face(m, P, tint=1.):
    """a flat piece seen from both sides"""
    n = (Vector(P[1]) - Vector(P[0])).cross(Vector(P[2]) - Vector(P[0])).normalized()
    for q, s in ((P, 1), (P[::-1], -1)): add(m, [tuple(p) for p in q], [tuple(n * s)] * len(q), [list(range(len(q)))], [(p[0] * 2, p[1] * 2) for p in q], tint)
def ring(r0, r1, a0, a1, x0, x1, m='stonewall', gap=.006, ease=.012, n=4):
    """one stone of an arch, between two radii and two angles (0 at +y, a half turn over the top)"""
    n = max(1, seg(n, 1)); a0 += gap / r1; a1 -= gap / r1; P = [(r1 * math.cos(a), r1 * math.sin(a)) for a in np.linspace(a0, a1, n + 1)] + [(r0 * math.cos(a), r0 * math.sin(a)) for a in np.linspace(a1, a0, n + 1)]; slab(m, P, x0, x1, ease)
def board():
    """a metre of the boards round a lane, stretched to fit: 6 cm thick, 10 cm above the felt and 5 below"""
    P = [(-.030, -.05), (.030, -.05), (.030, .070), (.0255, .075), (.0255, .080), (.030, .085), (.030, .100), (-.030, .100), (-.030, .085), (-.0255, .080), (-.0255, .075), (-.030, .070)]; slab('enamel', P, -.5, .5, 0)
    c = [(.036 * math.cos(a) if abs(math.cos(a)) > .02 else 0, .100 + .017 * max(0, math.sin(a)) ** .6) for a in np.linspace(0, math.pi, seg(12, 5))]; slab('cream', c, -.5, .5, 0)
def post(): lathe('cream', [(.060, -.05), (.060, .085), (.052, .092), (.052, .098), (.060, .105), (.060, .150), (.054, .158)], None, 36); lathe('enamel', [(.0612, .020), (.0622, .023), (.0622, .070), (.0612, .073)], None, 36); lathe('enamel', [(.054, .157), (.062, .168), (.064, .186), (.056, .210), (.036, .228), (0, .234)], None, 36); lathe('bronze', [(.0605, .112), (.063, .116), (.0605, .120)], None, 36)
def teemat(): rbox('rubber', (.34, .50, .006), (0, 0, .002), r=.0025); rbox('turf', (.29, .45, .004), (0, 0, .0048), r=.0015); [rbox('turfwhite', (.012, .40, .001), (x, 0, .0067), r=0) for x in (-.115, .115)]
def lamp(p, h=.16):
    lathe('iron', [(.030, 0), (.045, .012), (.045, .022)], at(p), 12); lathe('lamp', [(.036, .022), (.046, .022 + h * .6), (.0, .022 + h * .6)], at(p), 6); [tube('iron', [Vector(p) + Vector((.040 * math.cos(a), .040 * math.sin(a), .022)), Vector(p) + Vector((.050 * math.cos(a), .050 * math.sin(a), .022 + h * .6))], .004, 4) for a in np.arange(6) * math.pi / 3]
    lathe('iron', [(.060, .020 + h * .6), (.062, .030 + h * .6), (.020, .010 + h), (.008, .02 + h), (.012, .035 + h), (0, .045 + h)], at(p), 12)
def sign():
    """a hole's sign: its words are the game's, on the cream (x .024, .40 to .90 up, .72 across)"""
    for s in (-1, 1): y = s * .40; rbox('timber', (.052, .052, 1.18), (-.004, y, .42), r=.007); lathe('bronze', [(.020, 0), (.020, .008), (.028, .018), (.030, .034), (.020, .052), (0, .058)], at((-.004, y, 1.008)), 18); lathe('stone', [(0, .030), (.065, .030), (.075, .018), (.078, -.06)], at((-.004, y, 0)), 14)
    slab('timber', arch(.752, .375, .925, .050), -.022, .012, .006); slab('cream', arch(.700, .400, .900, .044), .006, .022, .003); w = .700
    top = [(y, .832) for y in (-w / 2, w / 2)] + [(y, .900 + .044 * (1 - (2 * y / w) ** 2)) for y in np.linspace(w / 2, -w / 2, seg(20, 6))]; slab('enamel', top, .010, .026, .002)
def welcome():
    """the big one over the far fence: words at x .05, 1.4 to 2.8 up, 4.2 across"""
    for s in (-1, 1):
        y = s * 2.20; rbox('timber', (.16, .16, 3.35), (-.03, y, 1.33), r=.014); rbox('bronze', (.18, .18, .02), (-.03, y, 3.01), r=.004); rbox('stonewall', (.42, .42, .55), (-.03, y, .20), r=.03); rbox('stone', (.48, .48, .06), (-.03, y, .50), r=.015); lamp((-.03, y, 3.02), .26)
        tube('timber', [(-.03, y, 1.05), (-.03, y - s * .42, 1.38)], .035, wide=.07, up=(1, 0, 0))
    slab('timber', arch(4.24, 1.36, 2.86, .22, .04), -.06, .015, .014); slab('cream', arch(4.10, 1.42, 2.80, .20, .03), .010, .046, .006); w = 4.10
    top = [(y, 2.66) for y in (-w / 2, w / 2)] + [(y, 2.80 + .20 * (1 - (2 * y / w) ** 2)) for y in np.linspace(w / 2, -w / 2, seg(30, 8))]; slab('enamel', top, .02, .052, .004); badge((.056, 0, 2.86), .115)
def picket(): P = [(-.034, -.06), (.034, -.06), (.034, .62), (.041, .640), (.030, .668), (.012, .700), (0, .716), (-.012, .700), (-.030, .668), (-.041, .640), (-.034, .62)]; slab('white', P, -.011, .011, .003)
def fencepost(): rbox('white', (.085, .085, .92), (0, 0, .38), r=.007); rbox('white', (.112, .112, .020), (0, 0, .848), r=.005); lathe('white', [(.030, 0), (.022, .012), (.026, .022), (.042, .042), (.046, .064), (.036, .090), (.016, .104), (0, .107)], at((0, 0, .856)), 20)
def rail(): rbox('white', (1., .026, .058), (0, 0, 0), r=.004)      # a metre along x, stretched
def gatepost(): rbox('stonewall', (.34, .34, .42), (0, 0, .15), r=.022); rbox('stone', (.40, .40, .05), (0, 0, .385), r=.012); rbox('white', (.14, .14, 1.25), (0, 0, .98), r=.010); rbox('white', (.18, .18, .03), (0, 0, 1.60), r=.006); lamp((0, 0, 1.615), .24); badge((.071, 0, 1.18), .052)
def flower():
    """a clump: leaves, and blooms in the instance's own colour"""
    R = np.random.RandomState(6)
    for k in range(int(30 * max(Q, .4))):
        a, t = R.uniform(0, 6.283), R.uniform(.25, 1.15); L = R.uniform(.09, .15); w = R.uniform(.012, .020) / max(Q, .5); d = Vector((math.cos(a) * math.cos(t), math.sin(a) * math.cos(t), math.sin(t))); s = Vector((-math.sin(a), math.cos(a), 0)); o = Vector((R.uniform(-.045, .045), R.uniform(-.045, .045), -.005)); b = o + d * L * .55; e = o + d * L - Vector((0, 0, L * .22)); v = R.uniform(.7, 1.35)
        face('leaf', [o, b - s * w, e, b + s * w], v)
    for k in range(7 if Q > .3 else 4):
        a, r = k * 2.4 + .5, .022 + .019 * k ** .7; c = Vector((r * math.cos(a), r * math.sin(a), .150 + R.uniform(-.025, .030))); n = Vector((math.cos(a) * .45, math.sin(a) * .45, 1)).normalized(); u = n.orthogonal().normalized(); w = n.cross(u); rad = .030; tube('leaf', [Vector((c.x * .4, c.y * .4, 0)), c], .0022 if Q > .3 else .004, 4)
        m = 6 if Q > .3 else 4
        for j in range(m):
            q = j * 2 * math.pi / m; d = u * math.cos(q) + w * math.sin(q); s = n.cross(d); pt = [c + n * .003, c + d * rad * .6 - s * rad * .46 + n * .008, c + d * rad * 1.05 - s * rad * .20 + n * .003, c + d * rad * 1.05 + s * rad * .20 + n * .003, c + d * rad * .6 + s * rad * .46 + n * .008]
            for t in ([pt[0], pt[1], pt[2]], [pt[0], pt[2], pt[3]], [pt[0], pt[3], pt[4]]): face('enamel', t)
        lathe('stamen', [(.009, .003), (.0085, .008), (.004, .012), (0, .0125)], Matrix.Translation(c) @ n.to_track_quat('Z', 'Y').to_matrix().to_4x4(), 8)
def lump(m, size, seed, rough=.22, sub=3, M=None):
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=sub if Q > .7 else sub - 1 if Q > .3 else 1, radius=1); R = np.random.RandomState(seed); D = R.randn(14, 3); D /= np.linalg.norm(D, axis=1)[:, None]; cut_ = R.uniform(.62, .95, 14); G = R.randn(6, 3) * 2.2; ph = R.uniform(0, 6, 6)
    for v in bm.verts:
        p = np.array(v.co[:]); s = min([1.] + [c_ / max(1e-6, p @ d) for d, c_ in zip(D, cut_) if p @ d > c_]); s *= 1 + rough * .12 * sum(math.sin(g @ p + h) for g, h in zip(G, ph)); v.co = Vector(p * s * np.array(size))
    add_bm(m, bm, M, 32)
def rocks(k): lump('rock', ((.105, .085, .075), (.085, .095, .062), (.120, .080, .088))[k], 20 + k, sub=4)
def bed():
    """a flower bed 2.6 by 2.0: raked soil inside a ring of stones"""
    lathe('soil', [(1.0, .010), (.93, .030), (.70, .052), (.35, .066), (0, .070)], Matrix.Diagonal((1.24, .94, 1, 1)), 40, 60); n = 34; R = np.random.RandomState(2)
    for k in range(n): a = k * 2 * math.pi / n; lump('stonewall', (.085 + R.uniform(-.012, .012), .112 + R.uniform(-.014, .010), .070 + R.uniform(-.014, .014)), 40 + k, sub=2, M=at((1.27 * math.cos(a), .97 * math.sin(a), .022), (0, 0, math.atan2(.97 * math.sin(a) * 1.27, 1.27 * math.cos(a) * .97) + R.uniform(-.15, .15))))
def lily(bloom=False):
    n = seg(26, 9); a = np.linspace(.22, 2 * math.pi - .22, n); r = [.085 * (1 + .03 * math.sin(5 * t)) for t in a]; bm = bmesh.new(); c = bm.verts.new((0, 0, .003)); i = [bm.verts.new((q * .6 * math.cos(t), q * .6 * math.sin(t), .0035)) for q, t in zip(r, a)]; e = [bm.verts.new((q * math.cos(t), q * math.sin(t), .0065)) for q, t in zip(r, a)]
    for k in range(n - 1): bm.faces.new((c, i[k], i[k + 1])); bm.faces.new((i[k], e[k], e[k + 1], i[k + 1]))
    add_bm('lily', bm, None, 70); up = [n_ for n_ in PARTS['lily'][1]]
    if up[0][2] < 0: V_, N_, F_, U_, T_ = PARTS['lily']; PARTS['lily'] = (V_, [(-x, -y, -z) for x, y, z in N_], [f[::-1] for f in F_], U_, T_)
    if bloom:
        for l_, (m, h, o) in enumerate(((9, .034, .042), (8, .046, .030), (6, .052, .017))):
            for j in range(m):
                q = j * 2 * math.pi / m + l_ * .35; d = Vector((math.cos(q), math.sin(q), 0)); s = Vector((-d.y, d.x, 0)); b = Vector((0, 0, .008)); face('pink', [b, b + d * o * .7 - s * .011 + Vector((0, 0, h * .45)), b + d * o * 1.15 + Vector((0, 0, h)), b + d * o * .7 + s * .011 + Vector((0, 0, h * .45))], 1.15 - .12 * l_)
        lathe('stamen', [(.008, .010), (.010, .026), (.006, .032), (0, .033)], None, 10)
def plank(): rbox('timber', (.094, 1., .022), (0, 0, -.0055), r=.0035)      # a metre across, its top 5.5 mm up as the felt is; stretched
def water(): rbox('water', (1., 1., .010), (0, 0, 0), r=0)      # a metre of the pond, stretched
def bridgerail():
    """80 cm of a bridge's rope rail, along x"""
    for x in (-.4, .4): lathe('timber', [(.017, -.09), (.017, .185), (.012, .192), (.016, .200), (.021, .214), (.016, .230), (0, .235)], at((x, 0, 0)), 14)
    for z in (.095, .175): tube('sail', [(x, 0, z - .030 * (1 - (x / .4) ** 2)) for x in np.linspace(-.4, .4, seg(13, 5))], .0062, 7)
    tube('timber', [(-.4, 0, -.030), (.4, 0, -.030)], .020, wide=.030)
def portal():
    """a tunnel's mouth, its face at x = 0 and 30 cm deep behind: the arch 72 cm inside, from 4 cm below"""
    M0 = 17
    for k in range(M0): a0, a1 = math.pi * k / M0, math.pi * (k + 1) / M0; key = k == M0 // 2; ring(.72, 1.02 if key else .93 + .025 * (k % 2), a0, a1, -.30, .045 if key else .012 * (k % 2), 'stone' if key else 'stonewall')
    for s in (-1, 1):
        for j in range(4): z = .10 + .20 * j; rbox('stonewall', (.27, .27 - .035 * j, .19), (-.16, s * (1.075 - .022 * j - .012 * (j % 2)), z - .04), r=.020)
        rbox('stone', (.33, .30, .05), (-.16, s * 1.02, .785 - .02), r=.012); lamp((-.16, s * 1.04, .79), .17)
def barrel():
    """40 cm along of the tunnel between its mouths, stretched to fit"""
    n = 15
    for j in range(2):
        for k in range(n + (j % 2)): a0, a1 = max(0, (k - .5 * (j % 2)) / n) * math.pi, min(1, (k + 1 - .5 * (j % 2)) / n) * math.pi; ring(.72, .845 + .010 * ((k * 7 + j * 3) % 3), a0, a1, -.4 + .2 * j + .004, -.2 + .2 * j - .004, n=2)
    slab('dark', [(.80 * math.cos(a), .80 * math.sin(a)) for a in np.linspace(0, math.pi, seg(20, 8))] + [(.722 * math.cos(a), .722 * math.sin(a)) for a in np.linspace(math.pi, 0, seg(20, 8))], -.4, 0, 0)
HM, DM = .17, .80      # the windmill's way through: 17 cm either side, 1.6 m long
def mill():
    """a smock mill over the lane; its sails (MiniSail) turn about y 0, z .985 at x .90"""
    for s in (-1, 1): bm = bmesh.new(); bm.free(); rbox('stucco', (2 * DM - .04, .70, .62), (0, s * (HM + .37), .29), r=.012)
    rbox('stucco', (2 * DM - .04, .60, .30), (0, 0, .45), r=.010)
    for x in (-1, 1):
        for s in (-1, 1):
            for j in range(4): d = .03 * (j % 2); rbox('stonewall', (.11 + d, .15 + d, .142), (x * (DM - .035 - d / 2), s * (.90 - .05 - d / 2), .055 + .150 * j), r=.014)      # the corners
            for j in range(2): rbox('stonewall', (.055, .085 + .02 * (j % 2), .125), (x * (DM - .005), s * (HM + .052 + .01 * (j % 2)), .045 + .135 * j), r=.010)      # round the way through
        for k in range(5): a0 = .35 + k * (math.pi - .70) / 5; P = [(q * math.cos(a), .185 + (q * math.sin(a) - .055)) for q, a in ((.275, a0 + .02), (.275, a0 + (math.pi - .7) / 5 - .02), (.200, a0 + (math.pi - .7) / 5 - .02), (.200, a0 + .02))]; slab('stone' if k == 2 else 'stonewall', P, min(x * (DM - .03), x * (DM + .025)), max(x * (DM - .03), x * (DM + .025)), .008)
        for s in (-1, 1):                                                                                    # little windows with shutters
            y = s * .55; rbox('window', (.02, .15, .17), (x * (DM - .018), y, .34), r=.002); [rbox('white', (.030, w, h), (x * (DM - .012), y + dy, .34 + dz), r=.003) for w, h, dy, dz in ((.18, .020, 0, .092), (.18, .024, 0, -.094), (.018, .19, .083, 0), (.018, .19, -.083, 0), (.010, .17, 0, 0), (.15, .010, 0, 0))]
            for t in (-1, 1): rbox('enamel', (.022, .075, .19), (x * (DM - .010), y + t * .135, .34), r=.004)
    rbox('stone', (2 * DM + .05, 1.86, .045), (0, 0, .615), r=.012)
    for y in (-.93, .93): rbox('white', (2 * DM + .06, .030, .030), (0, y, .82), r=.005)                     # the gallery
    for x in (-.83, .83): [rbox('white', (.030, .62, .030), (x, s * .61, .82), r=.005) for s in (-1, 1)]
    for y in (-.93, .93): [rbox('white', (.022, .022, .20), (x, y, .73), r=.003) for x in np.linspace(-.80, .80, 11)]
    for x in (-.83, .83): [rbox('white', (.022, .022, .20), (x, s * y, .73), r=.003) for s in (-1, 1) for y in np.linspace(.32, .80, 5)]
    oct_ = lambda r, z, o=math.pi / 8: [Vector((r * math.cos(k * math.pi / 4 + o), r * .96 * math.sin(k * math.pi / 4 + o), z)) for k in range(8)]
    n = 13 if Q > .3 else 1; rad = lambda z: .74 - .24 * ((z - .63) / 1.15) ** .85                             # the body: lapped boards on eight sides
    for j in range(n):
        z0, z1 = .63 + 1.15 * j / n, .63 + 1.15 * (j + 1) / n; A_, B_ = oct_(rad(z0) + .012, z0), oct_(rad(z1) - .002, z1 + .004)
        bm = bmesh.new(); a, b = [bm.verts.new(p) for p in A_], [bm.verts.new(p) for p in B_]; [bm.faces.new((a[k], a[(k + 1) % 8], b[(k + 1) % 8], b[k])) for k in range(8)]; bm.faces.new(a[::-1]); bm.faces.new(b); add_bm('enamel', bm, None, 20)
    for k in range(8): p, q = oct_(rad(.63) + .010, .63)[k], oct_(rad(1.78) + .002, 1.78)[k]; tube('white', [p.lerp(q, t) for t in np.linspace(0, 1, 5)], .016, 4)
    for x, rot in ((1, 0), (-1, 0)):
        z = 1.42 if x > 0 else 1.10; X_ = x * (rad(z) * .925 + .002); lean = -x * .20; rbox('window', (.03, .15, .20), (X_, 0, z), (0, lean, 0), .003); [rbox('white', (.045, w, h), (X_ + dz * -x * .20, dy, z + dz), (0, lean, 0), .004) for w, h, dy, dz in ((.19, .024, 0, .108), (.19, .028, 0, -.110), (.020, .22, .085, 0), (.020, .22, -.085, 0), (.011, .20, 0, 0), (.15, .011, 0, 0))]
    rbox('timber', (.05, .30, .46), (-.70, 0, .86), (0, .20, 0), .008); rbox('white', (.045, .36, .51), (-.690, 0, .87), (0, .20, 0), .006); lathe('bronze', [(.012, 0), (.012, .02), (0, .022)], at((-.735, .10, .85), (0, -math.pi / 2, 0)), 10)
    rbox('timber', (.62, .15, .15), (.56, 0, .985), r=.015); rbox('shingle', (.60, .26, .030), (.54, .060, 1.085), (-.55, 0, 0), .006); rbox('shingle', (.60, .26, .030), (.54, -.060, 1.085), (.55, 0, 0), .006); tube('iron', [(.80, 0, .985), (.905, 0, .985)], .026, 14)      # the shaft's housing
    lathe('white', [(.555, 1.765), (.590, 1.775), (.590, 1.815), (.555, 1.825)], Matrix.Rotation(math.pi / 8, 4, 'Z') @ Matrix.Diagonal((1, .96, 1, 1)), 24)
    lathe('shingle', [(.596 * math.cos(t * math.pi / 2) ** .80, 1.812 + .56 * math.sin(t * math.pi / 2)) for t in np.linspace(0, .97, 12)] + [(0, 2.37)], Matrix.Diagonal((1, .96, 1, 1)), 34)      # (under the shingles, so nothing shows between them)
    for j in range(11 if Q > .3 else 4):                                                                      # the cap, shingled
        m = 11 if Q > .3 else 4; f = lambda t: (.600 * math.cos(t * math.pi / 2) ** .80, 1.815 + .56 * math.sin(t * math.pi / 2) ** 1.0); (r0, z0), (r1, z1) = f(j / m), f(min(.985, (j + 1) / m)); k = seg(34 - j * 2, 10)
        for i in range(k):
            a0, a1 = (i + .5 * (j % 2)) * 2 * math.pi / k, (i + 1 + .5 * (j % 2)) * 2 * math.pi / k - .012; p = [Vector((r * math.cos(a), r * .96 * math.sin(a), z)) for r, a, z in ((r0 + .014, a0, z0 - .008), (r0 + .014, a1, z0 - .008), (r1 + .004, a1, z1 + .012), (r1 + .004, a0, z1 + .012))]; nm = ((p[1] - p[0]).cross(p[3] - p[0])).normalized(); t = RND.uniform(.70, 1.28)
            add('shingle', [q[:] for q in p] + [p[0][:], p[1][:], (p[1] * .985)[:], (p[0] * .985)[:]], [nm[:]] * 4 + [(0, 0, -1)] * 4, [[0, 1, 2, 3], [4, 7, 6, 5]], [(q.x, q.z) for q in p] * 2, t)
    lathe('bronze', [(.05, 2.355), (.055, 2.37), (.02, 2.39), (.012, 2.45), (.030, 2.475), (.030, 2.50), (.008, 2.52), (.004, 2.60), (0, 2.605)], None, 18); [lamp((.80 * 1.0, s * .86, .64), .13) for s in (-1, 1)]
def sail():
    """one sail, hanging from the hub at 0: a stock, a lattice either side and its cloth; it turns in the y-z plane"""
    rbox('timber', (.034, .042, .985), (0, 0, -.475), r=.006); rbox('enamel', (.038, .050, .10), (0, 0, -.918), r=.006)
    for z in np.linspace(-.24, -.95, 9): rbox('timber', (.012, .225, .012), (.002, 0, z), r=.002)
    for y in (-.108, -.062, .062, .108): rbox('timber', (.012, .010, .72), (.002, y, -.595), r=.002)
    bm = bmesh.new(); m, k = seg(8, 2), seg(14, 3)
    for s in (-1, 1): G = [[bm.verts.new((-.008 - .012 * math.sin(math.pi * i / m), s * (.022 + .082 * i / m), -.245 - .69 * j / k)) for i in range(m + 1)] for j in range(k + 1)]; [bm.faces.new((G[j][i], G[j][i + 1], G[j + 1][i + 1], G[j + 1][i])) for j in range(k) for i in range(m)]
    M_ = bm.copy(); add_bm('sail', bm, None, 80); bmesh.ops.recalc_face_normals(M_, faces=M_.faces); bmesh.ops.reverse_faces(M_, faces=M_.faces); M_.normal_update(); add('sail', [v.co[:] for f in M_.faces for v in f.verts], [f.normal[:] for f in M_.faces for v in f.verts], [list(range(4 * i, 4 * i + 4)) for i in range(len(M_.faces))], [(0, 0)] * 4 * len(M_.faces)); M_.free()
def hub(): R_ = Matrix.Rotation(math.pi / 2, 4, 'Y'); lathe('iron', [(.075, -.05), (.085, -.04), (.085, .03), (.075, .04), (.050, .045)], R_, 24); lathe('bronze', [(.050, .044), (.048, .060), (.030, .074), (0, .078)], R_, 24); [bolt((.040, .064 * math.cos(a), .064 * math.sin(a)), .006) for a in np.arange(8) * math.pi / 4 + .39]
PIECES = {'MiniMill': mill, 'MiniSail': sail, 'MiniHub': hub, 'MiniPortal': portal, 'MiniBarrel': barrel, 'MiniBoard': board, 'MiniPost': post, 'MiniTeeMat': teemat, 'MiniSign': sign, 'MiniWelcome': welcome, 'MiniPicket': picket, 'MiniFencePost': fencepost, 'MiniRail': rail, 'MiniGatePost': gatepost,
    'MiniFlower': flower, 'MiniBed': bed, 'MiniRock0': lambda: rocks(0), 'MiniRock1': lambda: rocks(1), 'MiniRock2': lambda: rocks(2), 'MiniLily': lily, 'MiniLotus': lambda: lily(True), 'MiniPlank': plank, 'MiniBridgeRail': bridgerail, 'MiniWater': water}
PLACES = {'MiniMill': (0, 0, 0), 'MiniPortal': (0, 5, .04), 'MiniSign': (2.6, 1.5, 0), 'MiniBed': (1.6, -2.2, 0), 'MiniGatePost': (1.5, 8, 0), 'MiniTeeMat': (4.0, 0, .004), 'MiniWelcome': (-4, 9, 0)}
R0 = np.random.RandomState(5); NUMBERS = []
COPIES = [('MiniSail', (.90, 0, .985)), ('MiniHub', (.90, 0, .985))] + [('MiniBoard', (3.0 - k, s * .63, 0)) for k in range(3) for s in (-1, 1)] + [('MiniPost', (2.2, .3, 0)), ('MiniPost', (1.7, -.25, 0))] + [('MiniBarrel', (-.30 - .4 * k, 5, .04)) for k in range(4)] \
    + [('MiniFlower', (1.6 + 1.05 * r * math.cos(a), -2.2 + .8 * r * math.sin(a), .05), a) for r, a in zip(np.sqrt(R0.rand(60)), R0.rand(60) * 6.28)] + [('MiniPicket', (2.0, 8.4 + .22 * k, 0)) for k in range(9)] + [('MiniFencePost', (2.0, 10.4, 0)), ('MiniRail', (1.976, 9.4, .18), math.pi / 2, (2, 1, 1)), ('MiniRail', (1.976, 9.4, .52), math.pi / 2, (2, 1, 1))] \
    + [('MiniPlank', (3 - .11 * k, -5, 0), 0, (1, .68, 1)) for k in range(22)] + [('MiniBridgeRail', (2.6 - .8 * k, -5 + s * .36, 0)) for k in range(3) for s in (-1, 1)] + [('MiniLily', (2.4, -5.7, 0)), ('MiniLotus', (1.9, -5.8, 0), 1), ('MiniLily', (2.1, -5.55, 0), 2), ('MiniRock0', (3.2, -5.8, .03)), ('MiniRock1', (3.0, -5.95, .03), 1), ('MiniRock2', (3.4, -5.6, .03), 2)]
VIEWS = {'mill': ((5.2, -1.9, 1.7), (0, 0, 1.05), 40), 'millback': ((-4.4, 2.6, 1.7), (0, 0, 1.1), 40), 'tunnel': ((3.4, 3.6, 1.2), (-.3, 5, .4), 42), 'sign': ((4.6, .9, 1.05), (2.6, 1.5, .62), 60), 'bed': ((3.6, -3.4, 1.2), (1.6, -2.2, .08), 48), 'pond': ((4.3, -6.4, .75), (2.2, -5.2, .02), 45), 'gate': ((5.0, 7.6, 1.5), (1.8, 9.0, .75), 45), 'lane': ((3.9, -.2, .35), (2.0, 0, .05), 40), 'welcome': ((4.5, 10.0, 1.9), (-4, 9, 1.9), 45), 'shop': ((8.5, -2.5, 4.2), (0, 1.8, .2), 35)}
