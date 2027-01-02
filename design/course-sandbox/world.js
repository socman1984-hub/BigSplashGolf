// The mock-up's made-up hole: its shapes and its ground, in metres (x along the hole, z across it).
// Both the picture maker (scene.html) and the screens (screens.js) read this, so the labels, contours,
// hidden ground and side profile drawn over the pictures are worked out from the same ground.
const World = (() => {
  const X0 = -140, Z0 = -280, W = 760, H = 560;
  const sm = (a, b, x) => { const t = Math.max(0, Math.min(1, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
  const hash = (x, z) => { const s = Math.sin(x * 127.1 + z * 311.7) * 43758.5453; return s - Math.floor(s); };
  const noise = (x, z) => {
    const i = Math.floor(x), j = Math.floor(z), f = x - i, g = z - j, u = f * f * (3 - 2 * f), v = g * g * (3 - 2 * g);
    const a = hash(i, j), b = hash(i + 1, j), c = hash(i, j + 1), d = hash(i + 1, j + 1);
    return (a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * 2 - 1;
  };
  const fbm = (x, z) => noise(x, z) * .6 + noise(x * 2.1 + 9, z * 2.1 - 4) * .28 + noise(x * 4.3 - 7, z * 4.3 + 3) * .12;
  // a closed smooth outline through these points
  function smooth(P, n = 10) {
    const out = [], N = P.length;
    for (let i = 0; i < N; i++) {
      const a = P[(i + N - 1) % N], b = P[i], c = P[(i + 1) % N], d = P[(i + 2) % N];
      for (let k = 0; k < n; k++) {
        const t = k / n, t2 = t * t, t3 = t2 * t;
        out.push([0, 1].map((q) => .5 * (2 * b[q] + (c[q] - a[q]) * t + (2 * a[q] - 5 * b[q] + 4 * c[q] - d[q]) * t2 + (3 * b[q] - a[q] - 3 * c[q] + d[q]) * t3)));
      }
    }
    return out;
  }
  const rect = (x, z, l, w) => [[x - l / 2, z - w / 2], [x + l / 2, z - w / 2], [x + l / 2, z + w / 2], [x - l / 2, z + w / 2]];
  const fairwayPts = [[96, -4], [110, -18], [150, -21], [200, -22], [245, -29], [290, -49], [330, -68], [348, -64], [346, -46], [316, -27], [282, -4], [246, 19], [205, 23], [150, 15], [110, 11]];
  const greenPts = [[357, -66], [363, -78], [377, -83], [390, -75], [392, -59], [383, -46], [368, -45], [359, -54]];
  const forestPts = [[128, -50], [188, -46], [228, -64], [282, -84], [326, -102], [334, -121], [290, -134], [212, -129], [150, -114], [114, -82]];
  // (the same, open: a cart path)
  const route = (P) => smooth([P[0], ...P, P[P.length - 1]], 8).slice(8, -16);
  const S = {
    fairway: smooth(fairwayPts), green: smooth(greenPts),
    fairway5: smooth([[330, 96], [336, 118], [280, 128], [200, 122], [130, 128], [104, 116], [112, 94], [170, 92], [250, 100]]),
    green5: smooth([[46, 100], [58, 92], [76, 98], [80, 114], [66, 124], [48, 116]]),
    green3: smooth([[-52, -92], [-36, -98], [-22, -86], [-26, -68], [-44, -62], [-56, -74]]),
    fairway3: smooth([[-56, -106], [-28, -108], [-22, -160], [-30, -275], [-66, -275], [-62, -180]]),
    pond: smooth([[84, 50], [98, 36], [122, 34], [146, 40], [158, 54], [146, 68], [118, 74], [94, 68]]),
    tees: [['Black', rect(-10, 0, 9, 7), '#1d1d1d'], ['Blue', rect(3, 0, 9, 7), '#3d74f0'], ['White', rect(26, 1, 9, 7), '#ffffff'], ['Red', rect(58, 3, 9, 7), '#e24a3b']],
    bunkers: [
      smooth([[226, -40], [236, -46], [250, -44], [257, -38], [246, -35], [236, -33]]),
      smooth([[262, 20], [272, 12], [282, 12], [284, 20], [274, 27], [264, 28]]),
      smooth([[340, -80], [350, -86], [357, -82], [353, -74], [344, -73]]),
      smooth([[360, -38], [372, -38], [382, -34], [380, -27], [368, -28], [358, -31]]),
      smooth([[396, -84], [402, -76], [401, -64], [396, -66], [394, -76]]),
      smooth([[84, 88], [94, 86], [98, 94], [90, 100], [82, 96]]),
      smooth([[196, 84], [212, 82], [220, 87], [208, 90]]),
    ],
    forests: [smooth(forestPts), smooth([[290, 46], [332, 14], [398, -8], [430, 10], [404, 58], [326, 74]]), smooth([[-34, 36], [54, 28], [76, 48], [74, 82], [0, 80], [-44, 68]]), smooth([[0, -42], [88, -46], [98, -92], [88, -150], [6, -156], [-8, -92]])],
    path: route([[-60, 24], [-14, 16], [40, 18], [80, 24], [150, 27], [205, 33], [250, 40], [292, 22], [330, -8], [372, -20], [408, -30], [430, -20], [448, 20]]),
    center: [[3, 0], [235, -2], [374, -63]], pin: [377, -67],
  };
  const box = (P) => P.b || (P.b = [Math.min(...P.map((p) => p[0])), Math.min(...P.map((p) => p[1])), Math.max(...P.map((p) => p[0])), Math.max(...P.map((p) => p[1]))]);
  // metres outside an outline (negative inside); 99 when well clear of it
  function sd(P, x, z, far = 40) {
    const b = box(P);
    if (x < b[0] - far || x > b[2] + far || z < b[1] - far || z > b[3] + far) return 99;
    let d = 1e9, inside = false;
    for (let i = 0, j = P.length - 1; i < P.length; j = i++) {
      const [ax, az] = P[j], [bx, bz] = P[i], ex = bx - ax, ez = bz - az;
      const t = Math.max(0, Math.min(1, ((x - ax) * ex + (z - az) * ez) / (ex * ex + ez * ez || 1)));
      d = Math.min(d, (x - ax - ex * t) ** 2 + (z - az - ez * t) ** 2);
      if ((bz > z) !== (az > z) && x < (ax - bx) * (z - bz) / (az - bz) + bx) inside = !inside;
    }
    return Math.sqrt(d) * (inside ? -1 : 1);
  }
  const K = [[-400, 13], [-60, 10], [0, 9], [60, 5.2], [112, 2.8], [172, 8.2], [235, 3.4], [300, 5.2], [372, 9.6], [450, 13], [800, 16]];
  function along(x) {
    for (let i = 1; i < K.length; i++) if (x <= K[i][0]) { const a = K[i - 1], b = K[i]; return a[1] + (b[1] - a[1]) * sm(a[0], b[0], x); }
    return 16;
  }
  const midZ = (x) => x < 235 ? -2 : -2 - (Math.min(x, 420) - 235) * .44;
  function base(x, z) {
    const off = Math.abs(z - midZ(x));
    return along(x) + fbm(x / 62, z / 62) * (.5 + 2.6 * sm(20, 90, off)) + 5 * sm(110, 280, off) + 26 * sm(300, 1500, Math.hypot(x - 200, z)) * (1 + fbm(x / 500, z / 500));
  }
  const POND = 1.5;
  function shaped(x, z) {
    let h = base(x, z), d;
    for (const [, P] of S.tees) { d = sd(P, x, z); if (d < 8) h += (base((P[0][0] + P[2][0]) / 2, 0) + .5 - h) * (1 - sm(1, 8, d)); }
    d = sd(S.green, x, z);
    if (d < 14) h += (9.7 + (x - 374) * .022 + (z + 63) * .012 + .35 * sm(-3, 5, x - 378 + (z + 63) * .4) - h) * (1 - sm(1.5, 14, d));
    for (const G of [S.green5, S.green3]) { d = sd(G, x, z); if (d < 12) { const b = box(G); h += (base((b[0] + b[2]) / 2, (b[1] + b[3]) / 2) + .6 - h) * (1 - sm(1, 12, d)); } }
    d = sd(S.pond, x, z);
    if (d < 18) h += (POND + .35 - h) * (1 - sm(1, 18, d)) - 2.2 * (1 - sm(-7, .5, d));
    for (const B of S.bunkers) { d = sd(B, x, z); if (d < 5) h += -1.25 * (1 - sm(-3.2, .1, d)) + .3 * sm(-.3, .5, d) * (1 - sm(.5, 5, d)); }
    return h;
  }
  const N = (W + 1), M = (H + 1), G = new Float32Array(N * M);
  for (let j = 0; j < M; j++) for (let i = 0; i < N; i++) G[j * N + i] = shaped(X0 + i, Z0 + j);
  function h(x, z) {
    const u = x - X0, v = z - Z0;
    if (u < 0 || v < 0 || u >= W || v >= H) return base(x, z);
    const i = Math.floor(u), j = Math.floor(v), f = u - i, g = v - j, k = j * N + i;
    return (G[k] * (1 - f) + G[k + 1] * f) * (1 - g) + (G[k + N] * (1 - f) + G[k + N + 1] * f) * g;
  }
  // a point along the hole's line, metres from the blue tee
  function lineAt(s) {
    for (let i = 1; i < S.center.length; i++) {
      const [a, b] = [S.center[i - 1], S.center[i]], L = Math.hypot(b[0] - a[0], b[1] - a[1]);
      if (s <= L || i === S.center.length - 1) return [a[0] + (b[0] - a[0]) * s / L, a[1] + (b[1] - a[1]) * s / L];
      s -= L;
    }
  }
  // can the eye (x, y, z) see this spot on the ground (trees left out)?
  function sees(e, x, z, up = .1) {
    const y = h(x, z) + up, D = Math.hypot(x - e[0], z - e[2]), n = Math.ceil(D / 1.5);
    for (let k = 1; k < n; k++) { const t = k / n; if (h(e[0] + (x - e[0]) * t, e[2] + (z - e[2]) * t) > e[1] + (y - e[1]) * t + .02) return false; }
    return true;
  }
  // a camera: project([x, y, z]) to pixels in w x h, or null behind it
  function camera(eye, to, fov, w, hh) {
    const n = (v) => { const l = Math.hypot(...v); return v.map((q) => q / l); }, dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const f = n(to.map((q, i) => q - eye[i])), r = n([-f[2], 0, f[0]]), u = [r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]];
    const s = hh / 2 / Math.tan(fov * Math.PI / 360);
    return { eye, to, fov, project(p) { const d = p.map((q, i) => q - eye[i]), z = dot(d, f); return z < .3 ? null : [w / 2 + dot(d, r) / z * s, hh / 2 - dot(d, u) / z * s, z]; } };
  }
  const eyeAt = (x, z, up = 1.7) => [x, h(x, z) + up, z];
  const views = { tee: { eye: eyeAt(-3.5, .4), to: [140, 5.6, -5], fov: 40, w: 1600, h: 900 }, landing: { eye: eyeAt(232, -3), to: [330, 6.6, -40], fov: 40, w: 840, h: 628 } };
  // the maps: middle, pixels a metre, size on the screen, and whether the hole plays up it
  const maps = { map: { cx: 236, cz: 4, ppm: 2.55, w: 1600, h: 900 }, mapup: { cx: 192, cz: -22, ppm: 1.42, w: 660, h: 628, up: true } };
  return { X0, Z0, W, H, POND, S, fairwayPts, greenPts, forestPts, smooth, sd, sm, noise, fbm, h, base, lineAt, sees, camera, eyeAt, views, maps, YD: 1.09361 };
})();
if (typeof module !== 'undefined') module.exports = World;
