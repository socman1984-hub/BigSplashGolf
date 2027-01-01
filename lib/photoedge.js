// An outline drawn roughly round mown grass (a fairway, a green, a tee) or sand in an aerial photo,
// moved onto the edge that can be seen there. Somebody looking at the photo draws it - the player's AI
// assistant - and knows which patch is meant; this only finds where exactly it ends. (lib/phototrace.js
// grows a patch from its middle instead, and stops at the mowing stripes.)
//
// Round the outline, at every step, the photo is read along a line across it. The edge is where it goes
// from light inside to darker outside, averaged over a little way along; the whole way round is then
// found at once as the closed path with the most edge under it that never jumps (dynamic programming).
// Where nothing shows (under a tree, in its shadow) the path stays near what was drawn.
//
// Positions are pixels of the photo; px is how many metres one is.

const clamp = (v, a, b) => Math.max(a, Math.min(b, v));

// How light a mown surface looks (mown grass is yellower and lighter than rough, sand lighter still),
// and how much a pixel isn't grass at all: paths and roofs, which are lighter than any grass and would
// otherwise be the strongest edge about. Once for a photo, used for every outline on it
export function readPhoto({ w, h, rgb }, blurPx = 1.5) {
  const n = w * h, light = new Float32Array(n), grey = new Float32Array(n);
  for (let i = 0, k = 0; i < n; i++, k += 3) {
    const r = rgb[k], g = rgb[k + 1], b = rgb[k + 2];
    light[i] = r * 0.5 + g * 0.8 - b * 0.3;
    grey[i] = g - Math.max(r, b) < 6 && light[i] > 110 ? 1 : 0;
  }
  return { w, h, light: blur(light, w, h, blurPx), grey: blur(grey, w, h, blurPx * 0.8) };
}

function blur(a, w, h, s) {
  const R = Math.max(1, Math.ceil(s * 3)), k = [];
  for (let i = -R; i <= R; i++) k.push(Math.exp(-0.5 * (i / s) ** 2));
  const sum = k.reduce((p, q) => p + q, 0), t = new Float32Array(a.length), o = new Float32Array(a.length);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { let v = 0; for (let i = -R; i <= R; i++) v += a[y * w + clamp(x + i, 0, w - 1)] * k[i + R]; t[y * w + x] = v / sum; }
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { let v = 0; for (let i = -R; i <= R; i++) v += t[clamp(y + i, 0, h - 1) * w + x] * k[i + R]; o[y * w + x] = v / sum; }
  return o;
}

// Points every step along a closed outline
function even(pts, step) {
  const P = [...pts, pts[0]], at = [0];
  for (let i = 1; i < P.length; i++) at.push(at[i - 1] + Math.hypot(P[i][0] - P[i - 1][0], P[i][1] - P[i - 1][1]));
  const L = at[at.length - 1], n = Math.max(12, Math.round(L / step)), out = [];
  for (let k = 0, i = 1; k < n; k++) {
    const s = (k * L) / n;
    while (at[i] < s) i++;
    const f = (s - at[i - 1]) / (at[i] - at[i - 1] || 1);
    out.push([P[i - 1][0] + (P[i][0] - P[i - 1][0]) * f, P[i - 1][1] + (P[i][1] - P[i - 1][1]) * f]);
  }
  return out;
}

// Smoothed without shrinking: a step in, and the same step out again
function smoothed(p, times) {
  const pass = (q, f) => q.map((c, i) => { const a = q[(i + q.length - 1) % q.length], b = q[(i + 1) % q.length]; return [c[0] + f * ((a[0] + b[0]) / 2 - c[0]), c[1] + f * ((a[1] + b[1]) / 2 - c[1])]; });
  for (let k = 0; k < times; k++) p = pass(pass(p, 0.5), -0.52);
  return p;
}

const CLEAR = 3;        // (how much lighter inside than out counts as an edge that shows)

// pts: the outline drawn, [[x, y], ..]. px: metres a pixel. reach: how far off it may have been drawn (m).
// sand: a bunker, which looks like a path to the rule below that keeps grass off paths.
// -> { pts, sure: 0-1, the part of the way round where an edge shows, hidden: [[x, y], ..] where none does }
export function snapOutline(photo, pts, { px = 0.4, reach = 5.5, step = 2.4, sand = false } = {}) {
  const { w, h, light, grey } = photo;
  const at = (a, x, y) => {
    x = clamp(x, 0, w - 1.001); y = clamp(y, 0, h - 1.001);
    const i = Math.floor(x), j = Math.floor(y), u = x - i, v = y - j, k = j * w + i;
    return (a[k] * (1 - u) + a[k + 1] * u) * (1 - v) + (a[k + w] * (1 - u) + a[k + w + 1] * u) * v;
  };
  let q = smoothed(even(pts, step / px), 2), shows = [];
  const turn = q.reduce((s, p, i) => { const b = q[(i + 1) % q.length]; return s + p[0] * b[1] - b[0] * p[1]; }, 0) > 0 ? 1 : -1;
  for (const R of [Math.round(reach / px), Math.round(Math.min(reach, 2.8) / px)]) {
    const n = q.length, m = 2 * R + 1;
    const N = q.map((_, i) => { const a = q[(i + n - 1) % n], b = q[(i + 1) % n], l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1; return [(turn * (b[1] - a[1])) / l, (-turn * (b[0] - a[0])) / l]; });
    const raw = new Float32Array(n * m), cost = new Float32Array(n * m), edge = new Float32Array(n * m);
    for (let i = 0; i < n; i++) for (let k = 0; k < m; k++) {
      const o = k - R; let e = 0;
      for (const d of [1, 2, 4, 6]) e += at(light, q[i][0] + N[i][0] * (o - d), q[i][1] + N[i][1] * (o - d)) - at(light, q[i][0] + N[i][0] * (o + d), q[i][1] + N[i][1] * (o + d));
      raw[i * m + k] = e / 4;
    }
    const best = [];
    for (let i = 0; i < n; i++) {
      let b = 0;
      for (let k = 0; k < m; k++) {
        let e = 0;
        for (let j = -2; j <= 2; j++) e += raw[((i + j + n) % n) * m + k];
        edge[i * m + k] = e / 5; b = Math.max(b, e / 5);
      }
      best.push(b);
    }
    // (measured against how strong this outline's edge usually is: with a fixed top, every place near a
    // strong edge would count the same, and the path would settle short of it)
    const top = Math.max(12, best.sort((a, b) => a - b)[Math.floor(n * 0.6)]);
    for (let i = 0; i < n; i++) {
      let path = 0;
      for (let k = 0; k < m; k++) {
        const o = k - R, e = edge[i * m + k] * (12 / top);
        // (a path, a road or a roof isn't crossed: from there on outward it costs too much)
        if (!sand && o >= -Math.ceil(1.6 / px)) path = Math.max(path, at(grey, q[i][0] + N[i][0] * (o - 1), q[i][1] + N[i][1] * (o - 1)));
        cost[i * m + k] = -clamp(e, -3, 12) + 0.05 * Math.abs(o) * px + 40 * path;
      }
    }
    // (twice round, and the middle of it kept: the two ends then meet)
    const from = new Int16Array(2 * n * m); let c = cost.slice(0, m);
    for (let i = 1; i < 2 * n; i++) {
      const d = new Float32Array(m);
      for (let k = 0; k < m; k++) {
        let b = Infinity, bj = k;
        for (let j = Math.max(0, k - 2); j <= Math.min(m - 1, k + 2); j++) { const v = c[j] + 1.2 * Math.abs(j - k); if (v < b) { b = v; bj = j; } }
        d[k] = b + cost[(i % n) * m + k]; from[i * m + k] = bj;
      }
      c = d;
    }
    let k = c.indexOf(Math.min(...c)); const way = new Array(2 * n);
    for (let i = 2 * n - 1; i >= 0; i--) { way[i] = k; k = from[i * m + k]; }
    const half = n >> 1, off = new Array(n);
    for (let i = half; i < half + n; i++) off[i % n] = way[i] - R;
    shows = off.map((o, i) => edge[i * m + o + R] > CLEAR);
    q = smoothed(q.map((p, i) => [p[0] + N[i][0] * off[i], p[1] + N[i][1] * off[i]]), 2);
  }
  return { pts: q, sure: Math.round((shows.filter(Boolean).length / shows.length) * 100) / 100, hidden: q.filter((_, i) => !shows[i]) };
}
