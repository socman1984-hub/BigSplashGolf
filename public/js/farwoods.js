// The woods beyond the course (the newer look, look.js): where they stand. The far land is a photo laid
// over the hills, and a wood on it was a flat green stain up close; as the Unreal game does
// (OTGCourseFarLand.cpp), trees stand wherever the photo shows woodland, thickest near the course.
// Only something to look at: the ball never gets there, and nothing here is exported.
// Drawn by Forest.buildFar (trees.js), all in one go.
import { hash } from './treeplace.js';

const ease = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
const soft = (x, z, k) => { const i = Math.floor(x), j = Math.floor(z), u = ease(0, 1, x - i), v = ease(0, 1, z - j); return (hash(i, j, k) * (1 - u) + hash(i + 1, j, k) * u) * (1 - v) + (hash(i, j + 1, k) * (1 - u) + hash(i + 1, j + 1, k) * u) * v; };

const SIDE = 1024, REACH = 4600;

// How wooded each spot of a photo is (0..1), as the Unreal game reads it: dark green, and uneven, as
// crowns and their shadows are; not turquoise rivers, snow or the blackest shade. Unlike there, ground as
// even as a field never counts, however dark: crops round a links came out as forest
export function woodCover(photo) {
  const W = photo.width, H = photo.height, step = Math.max(1, Math.round(W / SIDE)), n = Math.floor(W / step), m = Math.floor(H / step);
  const c = document.createElement('canvas'); c.width = W; c.height = H;
  const g = c.getContext('2d', { willReadFrequently: true }); g.drawImage(photo, 0, 0);
  const d = g.getImageData(0, 0, W, H).data, out = new Float32Array(n * m), rough = new Float32Array(n * m), bright = new Float32Array(n * m), leafy = new Uint8Array(n * m), N = step * step;
  for (let j = 0; j < m; j++) for (let i = 0; i < n; i++) {
    let R = 0, G = 0, B = 0, GG = 0;
    for (let y = 0; y < step; y++) for (let x = 0; x < step; x++) { const o = ((j * step + y) * W + i * step + x) * 4; R += d[o]; G += d[o + 1]; B += d[o + 2]; GG += d[o + 1] ** 2; }
    R /= N; G /= N; B /= N;
    const uneven = Math.sqrt(Math.max(0, GG / N - G * G));
    const green = ease(0.025, 0.24, (G - Math.max(R, B)) / Math.max(G, 24)), wood = 1 - ease(70, 144, G - 27 * ease(5, 22, uneven));
    const water = ease(2, 22, B - R) * ease(0.52, 0.72, B / Math.max(G, 1));
    out[j * n + i] = green * wood * (1 - water) * ease(14, 40, Math.max(G, R));
    rough[j * n + i] = uneven; bright[j * n + i] = G; leafy[j * n + i] = G > Math.max(R, B) * 1.03 && uneven > 1.2 && B < R * 1.15 + 6 ? 1 : 0;
  }
  // How uneven for how bright, over about 60 m: woods 0.07 to 0.2, crops about 0.03. The middle value, not the
  // mean: a hedge between two fields is uneven enough to make a wide wood of itself.
  // And darker than most of this photo's green land, since some photos are far brighter than others
  const land = [];
  for (let k = 0; k < n * m; k += 7) if (leafy[k]) land.push(bright[k]);
  land.sort((a, b) => a - b);
  const dark = Math.max(80, 0.75 * (land[land.length >> 1] || 0)), near = new Float32Array(13);
  for (let j = 0; j < m; j++) for (let i = 0; i < n; i++) {
    const o = j * n + i;
    if (out[o] < 0.05) continue;
    let k = 0, b = 0;
    for (let y = -2; y <= 2; y++) for (let x = -2; x <= 2; x++) {
      if ((x + y) & 1) continue;
      const q = Math.min(m - 1, Math.max(0, j + y)) * n + Math.min(n - 1, Math.max(0, i + x)), v = rough[q] / Math.max(bright[q], 24);
      let p = k++;
      for (; p > 0 && near[p - 1] > v; p--) near[p] = near[p - 1];
      near[p] = v; b += bright[q];
    }
    out[o] *= ease(0.045, 0.085, near[6]) * (1 - ease(dark, dark * 1.5, b / 13));
  }
  return { n, m, at: (u, v) => (u < 0 || v < 0 || u >= 1 || v >= 1 ? 0 : out[Math.floor(v * m) * n + Math.floor(u * n)]) };
}

// photo: { image, cx, cz, half }; bounds: the course's; groundAt(x, z): the land as drawn; kinds: the
// species standing on the course (one entry a tree); most: how many trees at the most; full: how many the
// graphics setting has for all the far woods, which sets how thick they stand
// open(x, z): whether a tree may stand at a spot inside the course's own square
export function farWoods({ photo, bounds, groundAt, kinds, broad, mountain, open, most, full = most }) {
  if (!kinds.length || !most) return [];
  const cover = woodCover(photo.image), wooded = (x, z) => cover.at((x - photo.cx + photo.half) / (2 * photo.half), (photo.cz + photo.half - z) / (2 * photo.half));
  const { minX, maxX, minZ, maxZ } = bounds, cx = (minX + maxX) / 2, cz = (minZ + maxZ) / 2;
  const leafy = kinds.filter(broad), firs = kinds.filter((k) => !broad(k));
  const base = groundAt(cx, cz), share = leafy.length / kinds.length;
  let seed = 61201;
  const rnd = () => ((seed = (seed * 16807) % 2147483647) / 2147483647);
  // (as many to a square metre as 1 / (r^2 + near^2): no rings, and no end to them near by)
  const near = 950, range = Math.log((REACH * REACH + near * near) / (near * near));
  const out = [];
  // (a tree to 75 m2 at the thickest with the most there can be, 70000: a set number of tries, so where
  // there's little woodland it isn't packed with them all)
  const tries = Math.round((Math.PI * near * near * range) / 75 * Math.min(1, full / 70000));
  for (let k = 0; k < tries && out.length < most; k++) {
    const r = Math.sqrt(near * near * Math.exp(range * rnd()) - near * near), a = rnd() * Math.PI * 2, x = cx + Math.cos(a) * r, z = cz + Math.sin(a) * r;
    const u = rnd(), v = rnd();
    const inside = x > minX && x < maxX && z > minZ && z < maxZ, w = wooded(x, z);
    if (w < 0.24 || u > ease(0.24, 0.75, w) * (1 - ease(REACH * 0.77, REACH, r)) || (inside && !open(x, z))) continue;
    const y = groundAt(x, z), slope = Math.hypot(groundAt(x + 12, z) - y, groundAt(x, z + 12) - y) / 12;
    if (v < ease(0.9, 1.5, slope)) continue;
    // Species in groves; fewer broadleaf trees the higher up, and fewest in the mountains
    const up = ease(60, 590, y - base), leaf = share * (mountain ? 0.45 : 1) * (1 - (1 - share) * up);
    const grove = 0.65 * soft(x / 120, z / 120, 1.7) + 0.35 * hash(x, z, 17.3), pool = (firs.length && grove > leaf) || !leafy.length ? firs : leafy;
    // (mountain woods are mostly spruce, whatever was planted on the course)
    const kind = pool === firs && mountain && hash(x, z, 6.6) < 0.72 ? 'spruce' : pool[Math.floor(hash(x, z, 4.7) * pool.length)];
    // (13 to 22 m; a little larger far off, where they're fewer, so a wood still closes over)
    const h = (13 + 9 * rnd()) * (0.72 + 0.45 * soft(x / 72, z / 72, 5.1)) * (1 + 0.35 * ease(1200, 4500, r));
    out.push({ x, z, y, h, kind });
  }
  return out;
}
