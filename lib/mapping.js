// A course the map has no holes for, mapped from its aerial photo by the player's AI assistant: the game's
// course builder opens it ("Map it with Claude"), the assistant marks the greens, tees, fairways and bunkers
// it sees through the tools here (lib/coursemcp.js has them), each outline moved onto the edge that shows
// (lib/photoedge.js), and gives the scorecard it found; the holes are put in order by the card
// (lib/holeorder.js); the player looks at the result on the builder's page, swaps holes that are the wrong
// way round, and has it built (lib/courselayout.js, lib/builder.js). Nothing is built before that.
//
// Kept in <courses>/.mapping/<osm type>-<osm id>/: map.json, the photo (photo.rgb, photo.json) and the
// picture for the player (review-<n>.jpg). The game's helper and the assistant's own program both read and write it.
//   map.json: { osmType, osmId, name, location, area, opened, state: 'open' | 'ready' | 'built', preparing,
//     error, shapes: [{ id, kind, pts, sure }], next: { green: 3, .. }, card: { source, holes: [{ par, index, yards }] },
//     club: [x, y], holes: [{ number, green, tee, fairways, tees, line, yards, walk, other, why }], spare, summary, picture }
// Places are metres from the photo's north-west corner, x right (east) and y down (south).

import fs from 'node:fs';
import path from 'node:path';
import jpeg from 'jpeg-js';
import { fetchPhotoRGB } from './imagery.js';
import { readPhoto, snapOutline } from './photoedge.js';
import { orderHoles, shareTees, middle } from './holeorder.js';
import { checkLayout } from './courselayout.js';

const PX = 0.4, MOST_PX = 6400, AROUND = 60;      // metres a pixel, the photo's longest side, and how far past the boundary it goes
const SHEET = 260, STEP = 230, VIEW = 1040;       // a sheet's side (m), how far apart they are, and a view's pixels
const KINDS = { green: 'g', tee: 't', fairway: 'f', bunker: 'b', water: 'w' };
const COLOURS = { green: [255, 255, 0], tee: [80, 210, 255], fairway: [255, 70, 220], bunker: [255, 130, 40], water: [90, 120, 255] };
const AREA = { green: [60, 3500], tee: [6, 4000], fairway: [300, 80000], bunker: [4, 15000], water: [20, 2000000] };   // (m2: outside it, something else was meant)
const REACH = { green: 2.6, tee: 2, fairway: 5, bunker: 2.4 };
const r1 = (v) => Math.round(v * 10) / 10;
const fin = Number.isFinite;
const areaOf = (p) => Math.abs(p.reduce((s, a, i) => { const b = p[(i + 1) % p.length]; return s + a[0] * b[1] - b[0] * a[1]; }, 0) / 2);
const inside = (poly, [x, y]) => { let on = false; for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) { const [a, b] = poly[i], [c, d] = poly[j]; if (b > y !== d > y && x < ((c - a) * (y - b)) / (d - b) + a) on = !on; } return on; };

// ------------------------------------------------------------------ the store

export const mapKey = (type, id) => (/^(way|relation|node)$/.test(type) && /^\d{1,15}$/.test(String(id)) ? `${type}-${id}` : null);
const root = (dir) => path.join(dir, '.mapping');
const folder = (dir, key) => path.join(root(dir), key);
export function readMap(dir, key) {
  if (!/^(way|relation|node)-\d{1,15}$/.test(key || '')) return null;
  try { return JSON.parse(fs.readFileSync(path.join(folder(dir, key), 'map.json'), 'utf8')); } catch { return null; }
}
export function writeMap(dir, key, m) {
  fs.mkdirSync(folder(dir, key), { recursive: true });
  const f = path.join(folder(dir, key), 'map.json');
  fs.writeFileSync(f + '.part', JSON.stringify(m));
  fs.renameSync(f + '.part', f);
  return m;
}
// The one opened last, and not built yet
export function latestMap(dir) {
  let names = [];
  try { names = fs.readdirSync(root(dir)); } catch { /* none */ }
  return names.map((k) => [k, readMap(dir, k)]).filter(([, m]) => m && m.state !== 'built').sort((a, b) => (a[1].opened < b[1].opened ? 1 : -1))[0]?.[0] || null;
}
// The player pressed the button: begun, or gone on with (fresh: from nothing)
export function openMap(dir, { osmType, osmId, name = '', location = '', area = null, fresh = false }) {
  const key = mapKey(osmType, osmId);
  if (!key) return null;
  if (fresh) dropMap(dir, key);
  const old = readMap(dir, key);
  return { key, map: writeMap(dir, key, { osmType, osmId: +osmId, shapes: [], next: {}, state: 'open', ...(old || {}), ...(old?.state === 'built' ? { state: 'ready' } : {}), name, location, area, opened: new Date().toISOString(), error: '' }) };
}
export function dropMap(dir, key) { if (readMap(dir, key)) fs.rmSync(folder(dir, key), { recursive: true, force: true }); }

// ------------------------------------------------------------------ the photo

const photoInfo = (dir, key) => { try { return JSON.parse(fs.readFileSync(path.join(folder(dir, key), 'photo.json'), 'utf8')); } catch { return null; } };
const pictures = new Map();   // (the last one read: 25 MB and more)
function photo(dir, key) {
  const info = photoInfo(dir, key);
  if (!info || !fs.existsSync(path.join(folder(dir, key), 'photo.rgb'))) return null;
  const was = pictures.get(key);
  if (was?.at === info.at) return was;
  const rgb = fs.readFileSync(path.join(folder(dir, key), 'photo.rgb'));
  if (rgb.length !== info.w * info.h * 3) return null;
  pictures.clear();
  pictures.set(key, { ...info, rgb });
  return pictures.get(key);
}
// The course's boundary found and its photo downloaded: about half a minute. Once, whoever asks first.
// load(type, id, log, area) -> lib/builder.js loadOsm's
export async function prepareMap(dir, key, { load, fetchPhoto = fetchPhotoRGB, log = () => {}, wait = 150000 }) {
  let m = readMap(dir, key);
  if (!m) throw new Error('That course isn\'t being mapped');
  const old = photoInfo(dir, key), same = (i) => i && fs.existsSync(path.join(folder(dir, key), 'photo.rgb')) && JSON.stringify(i.area) === JSON.stringify(m.area || null);
  if (same(old)) return m;
  if (m.preparing && Date.now() - m.preparing < 180000) {   // (the game is at it)
    for (const end = Date.now() + wait; Date.now() < end;) {
      await new Promise((ok) => setTimeout(ok, 1500));
      m = readMap(dir, key);
      if (!m) throw new Error('The player stopped mapping that course');
      if (same(photoInfo(dir, key))) return m;
      if (!m.preparing) break;
    }
  }
  writeMap(dir, key, { ...m, preparing: Date.now(), error: '' });
  try {
    log('Finding the boundary');
    const d = await load(m.osmType, m.osmId, () => {}, m.area || null);
    const toLL = (p) => d.frame.toLL(p), box = d.picked ? d.area : null;
    const ring = (d.boundary || []).map(toLL);
    const lats = ring.map((p) => p[0]), lons = ring.map((p) => p[1]);
    const c = d.area, midLat = (c.minlat + c.maxlat) / 2, kLat = 111132, kLon = 111320 * Math.cos((midLat * Math.PI) / 180);
    // (marks there already are measured from this corner: a photo got again covers the same ground)
    const B = old && m.shapes.length ? old.B : box || !ring.length ? { minLat: c.minlat, maxLat: c.maxlat, minLon: c.minlon, maxLon: c.maxlon }
      : { minLat: Math.min(...lats) - AROUND / kLat, maxLat: Math.max(...lats) + AROUND / kLat, minLon: Math.min(...lons) - AROUND / kLon, maxLon: Math.max(...lons) + AROUND / kLon };
    const W = (B.maxLon - B.minLon) * kLon, H = (B.maxLat - B.minLat) * kLat, px = Math.max(PX, Math.max(W, H) / MOST_PX);
    const w = Math.round(W / px), h = Math.round(H / px), rgb = Buffer.alloc(w * h * 3);
    // (in pieces, four at a time: the server takes long over a big one)
    const nx = Math.ceil(w / 1400), ny = Math.ceil(h / 1400), jobs = [];
    for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) jobs.push([Math.round((i * w) / nx), Math.round((j * h) / ny), Math.round(((i + 1) * w) / nx), Math.round(((j + 1) * h) / ny)]);
    let done = 0;
    const next = async () => {
      for (let q = jobs.shift(); q; q = jobs.shift()) {
        const [x0, y0, x1, y1] = q, at = { minLon: B.minLon + (x0 / w) * (B.maxLon - B.minLon), maxLon: B.minLon + (x1 / w) * (B.maxLon - B.minLon), maxLat: B.maxLat - (y0 / h) * (B.maxLat - B.minLat), minLat: B.maxLat - (y1 / h) * (B.maxLat - B.minLat) };
        const img = await fetchPhoto(at, x1 - x0, y1 - y0).catch(() => fetchPhoto(at, x1 - x0, y1 - y0));
        for (let y = 0; y < img.h; y++) Buffer.from(img.rgb.buffer, img.rgb.byteOffset + y * img.w * 3, img.w * 3).copy(rgb, ((y0 + y) * w + x0) * 3);
        log(`Photo ${++done} of ${nx * ny}`);
      }
    };
    await Promise.all([next(), next(), next(), next()]);
    if (!readMap(dir, key)) throw new Error('The player stopped mapping that course');
    fs.writeFileSync(path.join(folder(dir, key), 'photo.rgb'), rgb);
    const xy = ([lat, lon]) => [r1(((lon - B.minLon) / (B.maxLon - B.minLon)) * w * px), r1(((B.maxLat - lat) / (B.maxLat - B.minLat)) * h * px)];
    fs.writeFileSync(path.join(folder(dir, key), 'photo.json'), JSON.stringify({ at: Date.now(), B, w, h, px, area: m.area || null, boundary: ring.map(xy), water: d.features.water.filter((f) => !f.hole).map((f) => f.pts.map((p) => xy(toLL(p)))) }));
    const now = { ...readMap(dir, key), preparing: 0 };
    if (now.holes) draw(dir, key, now, photo(dir, key));   // (swapped while it was gone)
    return writeMap(dir, key, now);
  } catch (err) {
    const now = readMap(dir, key);
    if (now) writeMap(dir, key, { ...now, preparing: 0, error: err.message });
    throw err;
  }
}
const toLatLon = (i, [x, y]) => [i.B.maxLat - (y / (i.h * i.px)) * (i.B.maxLat - i.B.minLat), i.B.minLon + (x / (i.w * i.px)) * (i.B.maxLon - i.B.minLon)].map((v) => Math.round(v * 1e7) / 1e7);

// ------------------------------------------------------------------ pictures

// (figures and the shapes' letters, five wide and seven high)
const GLYPHS = { 0: 'ehhhhhe', 1: '4c4444e', 2: 'eh1248v', 3: 'eh161he', 4: '26aiv22', 5: 'vgu11he', 6: '68guhhe', 7: 'v124888', 8: 'ehhehhe', 9: 'ehhf12c', g: 'ehgnhhe', t: 'v444444', f: 'vgguggg', b: 'uhhuhhu', w: 'hhhllla' };
const rowBits = (c) => parseInt(c, 32);
function canvas(w, h) {
  const data = Buffer.alloc(w * h * 4, 255);
  const set = (x, y, c, a = 1) => {
    x = Math.round(x); y = Math.round(y);
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const o = (y * w + x) * 4;
    for (let k = 0; k < 3; k++) data[o + k] = data[o + k] * (1 - a) + c[k] * a;
  };
  const dot = (x, y, r, c, a = 1) => { for (let j = -Math.ceil(r); j <= r; j++) for (let i = -Math.ceil(r); i <= r; i++) if (i * i + j * j <= r * r) set(x + i, y + j, c, a); };
  const line = (a, b, c, t = 1) => { const n = Math.max(1, Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1]))); for (let k = 0; k <= n; k++) dot(a[0] + ((b[0] - a[0]) * k) / n, a[1] + ((b[1] - a[1]) * k) / n, t, c); };
  const text = (x, y, s, c, k = 2, back = true) => {
    const W = s.length * 6 * k - k; x = Math.round(Math.max(k, Math.min(w - W - k, x - W / 2))); y = Math.round(Math.max(k, Math.min(h - 8 * k, y - 3.5 * k)));
    if (back) for (let j = -k; j < 8 * k; j++) for (let i = -k; i < W + k; i++) set(x + i, y + j, [0, 0, 0], 0.72);
    [...s].forEach((ch, n) => [...(GLYPHS[ch] || '')].forEach((row, j) => { for (let i = 0; i < 5; i++) if (rowBits(row) & (16 >> i)) for (let q = 0; q < k * k; q++) set(x + (n * 6 + i) * k + (q % k), y + j * k + Math.floor(q / k), c); }));
  };
  return { data, set, dot, line, text, jpeg: (q = 86) => jpeg.encode({ width: w, height: h, data }, q).data };
}
// Part of the photo, drawn at k pixels a metre: { c, at(p) -> pixel }
function part(ph, x0, y0, w, h, k) {
  const W = Math.round(w * k), H = Math.round(h * k), c = canvas(W, H), s = 1 / (k * ph.px);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const fx = (x0 / ph.px) + (x + 0.5) * s - 0.5, fy = (y0 / ph.px) + (y + 0.5) * s - 0.5, o = (y * W + x) * 4;
    if (s > 1.5) {   // (made smaller: the mean of what a pixel covers)
      const n = Math.min(4, Math.ceil(s)); let q = 0; const v = [0, 0, 0];
      for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) { const a = Math.round(fx + ((i + 0.5) / n - 0.5) * s), b = Math.round(fy + ((j + 0.5) / n - 0.5) * s); if (a < 0 || b < 0 || a >= ph.w || b >= ph.h) continue; const t = (b * ph.w + a) * 3; q++; for (let z = 0; z < 3; z++) v[z] += ph.rgb[t + z]; }
      for (let z = 0; z < 3; z++) c.data[o + z] = q ? v[z] / q : 40;
      continue;
    }
    const i = Math.floor(fx), j = Math.floor(fy), u = fx - i, v = fy - j;
    if (i < 0 || j < 0 || i >= ph.w - 1 || j >= ph.h - 1) { c.data[o] = c.data[o + 1] = c.data[o + 2] = 40; continue; }
    const t = (j * ph.w + i) * 3, b = t + ph.w * 3;
    for (let z = 0; z < 3; z++) c.data[o + z] = (ph.rgb[t + z] * (1 - u) + ph.rgb[t + 3 + z] * u) * (1 - v) + (ph.rgb[b + z] * (1 - u) + ph.rgb[b + 3 + z] * u) * v;
  }
  return { c, at: (p) => [(p[0] - x0) * k, (p[1] - y0) * k] };
}
const outline = (v, pts, col, t) => pts.forEach((p, i) => v.c.line(v.at(p), v.at(pts[(i + 1) % pts.length]), col, t));

// The sheets the course is gone over in, west to east and north to south: [{ n, x, y }] (their corners)
export function sheets(info) {
  const W = info.w * info.px, H = info.h * info.px, out = [];
  const along = (L) => (L <= SHEET ? [(L - SHEET) / 2] : Array.from({ length: Math.ceil((L - SHEET) / STEP) + 1 }, (_, i, n = Math.ceil((L - SHEET) / STEP)) => (i * (L - SHEET)) / n));
  for (const y of along(H)) for (const x of along(W)) {
    let on = info.boundary.length ? 0 : 9;
    for (let j = 0; j <= 8; j++) for (let i = 0; i <= 8; i++) on += inside(info.boundary, [x + (i * SHEET) / 8, y + (j * SHEET) / 8]);
    if (on > 3) out.push({ n: out.length + 1, x: r1(x), y: r1(y) });
  }
  return out;
}
// All of it small, the sheets numbered
function overview(ph, m) {
  const W = ph.w * ph.px, H = ph.h * ph.px, k = 1100 / Math.max(W, H), v = part(ph, 0, 0, W, H, k);
  outline(v, ph.boundary, [255, 255, 255], 1);
  for (const s of m.shapes) outline(v, s.pts, COLOURS[s.kind], 0.8);
  for (const s of sheets(ph)) { const q = v.at([s.x + SHEET / 2, s.y + SHEET / 2]); v.c.text(q[0], q[1], String(s.n), [255, 255, 255], 2); }
  return v.c.jpeg();
}
function closeUp(ph, m, x, y, size, marks) {
  const k = VIEW / size, v = part(ph, x, y, size, size, k), every = size > 420 ? 50 : size > 160 ? 20 : 10;
  if (marks) for (const s of m.shapes) {
    outline(v, s.pts, COLOURS[s.kind], 1);
    for (const p of s.hidden || []) { const q = v.at(p); v.c.dot(q[0], q[1], 2.5, [255, 0, 0]); }
  }
  // (a cross every so many metres, and the figures along the top and the left)
  for (let gx = Math.ceil(x / every) * every; gx <= x + size; gx += every) for (let gy = Math.ceil(y / every) * every; gy <= y + size; gy += every) {
    const q = v.at([gx, gy]); for (let d = -4; d <= 4; d++) { v.c.set(q[0] + d, q[1], [255, 255, 255]); v.c.set(q[0], q[1] + d, [255, 255, 255]); }
  }
  const names = every === 10 ? 20 : every;
  for (let g = Math.ceil(x / names) * names; g <= x + size; g += names) if (g >= 0) v.c.text((g - x) * k, 9, String(g), [255, 235, 80], 2);
  for (let g = Math.ceil(y / names) * names; g <= y + size; g += names) if (g >= 0) v.c.text(0, (g - y) * k, String(g), [255, 235, 80], 2);
  if (marks) for (const s of m.shapes) { const q = v.at(middle(s.pts)); if (q[0] > 0 && q[1] > 0 && q[0] < VIEW && q[1] < VIEW) v.c.text(q[0], q[1], s.id, COLOURS[s.kind], 2); }
  return v.c.jpeg();
}
// For the player: the whole course with every outline, its holes' lines and numbers (doubtful ones in orange)
function review(ph, m) {
  const P = m.shapes.flatMap((s) => s.pts), box = P.length ? [Math.min(...P.map((p) => p[0])) - 30, Math.min(...P.map((p) => p[1])) - 30, Math.max(...P.map((p) => p[0])) + 30, Math.max(...P.map((p) => p[1])) + 30] : [0, 0, ph.w * ph.px, ph.h * ph.px];
  const w = box[2] - box[0], h = box[3] - box[1], k = 1600 / Math.max(w, h), v = part(ph, box[0], box[1], w, h, k);
  const used = new Set((m.holes || []).flatMap((q) => [q.green, ...q.fairways, ...q.tees]));
  for (const s of m.shapes) outline(v, s.pts, COLOURS[s.kind].map((c) => (m.holes && /green|fairway|tee/.test(s.kind) && !used.has(s.id) ? c * 0.5 : c)), 1.4);
  for (const q of m.holes || []) for (let i = 1; i < q.line.length; i++) v.c.line(v.at(q.line[i - 1]), v.at(q.line[i]), [255, 255, 255], 0.9);
  for (const q of m.holes || []) {
    const t = v.at(q.line[0]), g = v.at(q.line[q.line.length - 1]), on = q.why ? [255, 160, 40] : [255, 255, 255];
    v.c.dot(t[0], t[1], 17, [0, 0, 0], 0.82); v.c.text(t[0], t[1], String(q.number), on, 3, false);
    v.c.dot(g[0], g[1], 5, [255, 60, 60]);
  }
  return v.c.jpeg(85);
}

// ------------------------------------------------------------------ marking

const oval = (at, a, b, deg) => { const t = ((deg || 0) * Math.PI) / 180; return Array.from({ length: 24 }, (_, i) => { const q = (i / 12) * Math.PI, x = (a / 2) * Math.cos(q), y = (b / 2) * Math.sin(q); return [at[0] + x * Math.cos(t) - y * Math.sin(t), at[1] + x * Math.sin(t) + y * Math.cos(t)]; }); };
// An outline moved onto the edge that shows near it, in metres
function snapped(ph, kind, pts) {
  const px = pts.map((p) => [p[0] / ph.px, p[1] / ph.px]), M = Math.round(16 / ph.px);
  const x0 = Math.max(0, Math.floor(Math.min(...px.map((p) => p[0]))) - M), y0 = Math.max(0, Math.floor(Math.min(...px.map((p) => p[1]))) - M);
  const x1 = Math.min(ph.w, Math.ceil(Math.max(...px.map((p) => p[0]))) + M), y1 = Math.min(ph.h, Math.ceil(Math.max(...px.map((p) => p[1]))) + M), w = x1 - x0, h = y1 - y0;
  const rgb = Buffer.alloc(w * h * 3);
  for (let y = 0; y < h; y++) ph.rgb.copy(rgb, y * w * 3, ((y0 + y) * ph.w + x0) * 3, ((y0 + y) * ph.w + x1) * 3);
  const r = snapOutline(readPhoto({ w, h, rgb }), px.map((p) => [p[0] - x0, p[1] - y0]), { px: ph.px, reach: REACH[kind], step: kind === 'fairway' ? 2.4 : 1.2, sand: kind === 'bunker' });
  const back = (p) => [r1((p[0] + x0) * ph.px), r1((p[1] + y0) * ph.px)];
  return { pts: r.pts.map(back), sure: r.sure, hidden: r.hidden.map(back) };
}

// What about a hole should be looked at (the player's list and the picture): '' when nothing
function doubtOf(h, card) {
  const want = card?.yards?.[0], off = want ? h.yards - want : 0, out = [];
  if (h.said) out.push(h.said);
  if (want && Math.abs(off) > Math.max(30, want * 0.1)) out.push(`${Math.abs(off)} yards ${off < 0 ? 'shorter' : 'longer'} than the card`);
  if (h.other) out.push('the card fits another green nearly as well');
  if (h.walk > 450) out.push('a long way from the green before');
  return out.join('; ');
}
const withDoubts = (m) => m.holes.map((h) => ({ ...h, why: doubtOf(h, m.card?.holes?.[h.number - 1]) }));
function draw(dir, key, m, ph) {
  const n = (m.picture || 0) + 1, old = path.join(folder(dir, key), `review-${m.picture}.jpg`);
  fs.writeFileSync(path.join(folder(dir, key), `review-${n}.jpg`), review(ph, m));
  fs.rmSync(old, { force: true });
  m.picture = n;
}

// What the game shows of it: how far it has got and, when it's ready, the holes
export function mapState(dir, key) {
  const m = readMap(dir, key);
  if (!m) return { state: 'none' };
  const n = (k) => m.shapes.filter((s) => s.kind === k).length;
  return {
    key, state: m.state, preparing: !!m.preparing && Date.now() - m.preparing < 180000, photo: !!photoInfo(dir, key) && fs.existsSync(path.join(folder(dir, key), 'photo.rgb')), error: m.error || '', summary: m.summary || '',
    greens: n('green'), tees: n('tee'), fairways: n('fairway'), bunkers: n('bunker'), card: m.card?.holes?.length || 0, source: m.card?.source || '',
    holes: (m.holes || []).map((h) => ({ number: h.number, par: m.card?.holes?.[h.number - 1]?.par || 0, yards: h.yards, card: m.card?.holes?.[h.number - 1]?.yards?.[0] || 0, why: h.why || '' })),
    picture: m.picture ? path.join(folder(dir, key), `review-${m.picture}.jpg`) : '',
  };
}
// The player says hole a is really hole b: the two change places (the card stays with the numbers)
export function swapHoles(dir, key, a, b) {
  const m = readMap(dir, key), A = m?.holes?.find((h) => h.number === a), C = m?.holes?.find((h) => h.number === b);
  if (!A || !C || a === b) return false;
  A.number = b; C.number = a;
  // (the player has said which they are: not doubtful for another green any more)
  for (const h of [A, C]) { delete h.other; delete h.said; }
  m.holes.sort((p, q) => p.number - q.number);
  m.holes.forEach((h, i) => { const g = i && m.holes[i - 1].line; h.walk = g ? Math.round(Math.hypot(g[g.length - 1][0] - h.line[0][0], g[g.length - 1][1] - h.line[0][1])) : 0; });
  m.holes = withDoubts(m);
  const ph = photo(dir, key);
  if (ph) draw(dir, key, m, ph);
  writeMap(dir, key, m);
  return true;
}
// The layout it's built from (lib/courselayout.js)
export function layoutOf(dir, key) {
  const m = readMap(dir, key), i = photoInfo(dir, key);
  if (!m?.holes?.length || !i) throw new Error('This course hasn\'t been mapped yet');
  const ll = (p) => toLatLon(i, p), byId = new Map(m.shapes.map((s) => [s.id, s])), whose = new Map();
  for (const h of m.holes) for (const id of [h.green, ...h.fairways, ...h.tees]) whose.set(id, h.number);
  const shapes = {};
  for (const s of m.shapes) {
    const hole = whose.get(s.id) || null;
    // (a tee or green of no hole's isn't the course's: a practice green, an old tee - but it's mown there, so a green stays)
    if (s.kind === 'tee' && !hole) continue;
    (shapes[s.kind] ||= []).push({ hole, sure: s.sure, pts: s.pts.map(ll) });
  }
  return checkLayout({
    scorecard: m.card?.source, shapes,
    holes: m.holes.map((h) => ({ number: h.number, par: m.card?.holes?.[h.number - 1]?.par, index: m.card?.holes?.[h.number - 1]?.index, card: m.card?.holes?.[h.number - 1]?.yards?.[0], line: [...h.line.slice(0, -1), middle(byId.get(h.green).pts)].map(ll), ...(h.why ? { doubt: h.why } : {}) })),
  });
}
// Built: what it was made from is kept (to go back to it, or build it again), but for the big photo
export function mapBuilt(dir, key) {
  const m = readMap(dir, key);
  if (!m) return;
  writeMap(dir, key, { ...m, state: 'built' });
  pictures.delete(key);
  fs.rmSync(path.join(folder(dir, key), 'photo.rgb'), { force: true });
}

// ------------------------------------------------------------------ the assistant's tools

const METHOD = `How to map this course. Nothing is built until the player has looked at the result in the game and said yes.

1. Scorecard. Search the web for the course's scorecard by its full name and town: pars, handicaps and the yardages of every set of tees, hole by hole. Check it is this course: the town, the number of holes. Give it to set_scorecard with its address, longest tees first. If you can't find one, ask the player to type or photograph theirs; with only the pars it still works, less surely. A hole-by-hole map or tour of the course, if there is one, settles the order better than anything.
2. Marking. Go over the sheets in order with view_map_photo. On each, find every green, tee box, fairway and bunker and mark them with mark_shapes, then look again with the marks on. Shapes cut by a sheet's edge: look with x, y and size_m so the whole of it shows, and mark it once.
3. Order. order_holes works out which green, tees and fairway are which hole's from the card, and shows it. Look at it: the walks should be short, and the round should start and end by the clubhouse. What's wrong is usually a green, tee or fairway that isn't marked, or one marked twice. Put right a hole you can tell with "fixed".
4. finish_mapping, with what you're unsure of. Then tell the player to look at it in the game, on the course builder's page.

What things look like from above
- A green: the smoothest, palest patch, an oval or kidney 20 to 40 m across, often with a darker ring of fringe (mark the inner edge), bunkers by it and the path passing near.
- A tee box: a small flat patch, a rectangle or an oval, 5 to 15 m wide and up to 60 m long, mown a little shorter than what's round it. Several in a row to one hole. Easy to miss: look where a path passes, and behind the start of every fairway.
- A fairway: mown grass with a clear edge to the darker rough. Light and dark stripes inside it are mowing, not its edge. A par 5's may be in two parts: two outlines.
- A bunker: pale sand with a lip. Bare earth, mulch under trees and waste ground aren't bunkers.
- Practice greens by the clubhouse and a range aren't holes: leave them out, or mark the green and let the order leave it over.
- Draw along the edge you see, a point every 10 to 25 m on a fairway, closer on bends. Within a few metres is enough: each outline is moved onto the edge that shows. Where trees hide it, draw where it most likely runs.
- Where something can't be seen at all, don't make it up: say so in finish_mapping.
- The photo and the card can be from different years. Trust the photo for where things are, the card for par and length.`;

const point = { type: 'array', items: { type: 'number' }, minItems: 2, maxItems: 2 };
const obj = (properties, required = []) => ({ type: 'object', properties, required, additionalProperties: false });
const images = { 'anthropic/maxResultSizeChars': 400000 };
const MAP = { type: 'string', description: 'The map id, from map_course' };
export const MAP_TOOLS = [
  { name: 'map_course', title: 'Map a course from its aerial photo', open: true, _meta: images, description: 'For a course that has no holes on the map, which the player has pressed "Map it with Claude" for in the game\'s course builder: how to go about it, the whole photo with its sheets numbered, and what has been marked so far. Start here; call it again to go on with one cut short.', inputSchema: obj({ map: { ...MAP, description: 'A map id; left out, the one the player opened last' } }) },
  { name: 'view_map_photo', title: 'Look at part of the photo', read: true, _meta: images, description: 'A piece of the aerial photo, north up, with a grid in metres from the photo\'s north-west corner: x to the right, y down. Either a sheet by its number, or the place in the middle of it and its size.', inputSchema: obj({ map: MAP, sheet: { type: 'integer' }, x: { type: 'number' }, y: { type: 'number' }, size_m: { type: 'number', description: '60 to 800 (260 left out)' }, marks: { type: 'boolean', description: 'With what is marked drawn in: greens yellow, tees blue, fairways pink, bunkers orange, red dots where no edge shows (true left out)' } }, ['map']) },
  { name: 'mark_shapes', title: 'Mark greens, tees, fairways and bunkers', description: 'Draws outlines on the photo, each moved onto the edge that shows near it. Give "points" round it, or for a round one "at", "width_m" (left to right) and "length_m" (up and down), turned by "turn_deg" clockwise. With the id of one marked already, it is drawn again. "remove" takes marks out.', inputSchema: obj({
    map: MAP,
    shapes: { type: 'array', maxItems: 60, items: obj({ kind: { type: 'string', enum: Object.keys(KINDS), description: 'water: a pond the map leaves out (not moved onto an edge)' }, id: { type: 'string' }, points: { type: 'array', items: point, maxItems: 200 }, at: point, width_m: { type: 'number' }, length_m: { type: 'number' }, turn_deg: { type: 'number' }, as_drawn: { type: 'boolean', description: 'Left where you drew it: for when it was moved to the wrong edge' } }, ['kind']) },
    remove: { type: 'array', items: { type: 'string' } },
  }, ['map']) },
  { name: 'set_scorecard', title: 'Give the scorecard', description: 'The course\'s scorecard, hole by hole from the 1st, and where its clubhouse is on the photo.', inputSchema: obj({
    map: MAP, source: { type: 'string', description: 'The address it came from, or "the player"' },
    holes: { type: 'array', minItems: 1, maxItems: 36, items: obj({ par: { type: 'integer', minimum: 3, maximum: 6 }, index: { type: 'integer', description: 'Its handicap or stroke index' }, yards: { type: 'array', items: { type: 'number' }, maxItems: 8, description: 'In yards, every set of tees, longest first' } }, ['par']) },
    clubhouse: point,
  }, ['map', 'source', 'holes']) },
  { name: 'order_holes', title: 'Work out the order of the holes', _meta: images, description: 'Works out from the scorecard which green, tee and fairway are which hole\'s, and shows it with every length beside the card\'s. "fixed" settles what you can tell for yourself; the rest is worked out round it.', inputSchema: obj({ map: MAP, fixed: { type: 'array', maxItems: 36, items: obj({ hole: { type: 'integer' }, green: { type: 'string' }, tee: { type: 'string', description: 'Its back tee' }, fairways: { type: 'array', items: { type: 'string' }, maxItems: 2, description: 'None: []' } }, ['hole']) } }, ['map']) },
  { name: 'finish_mapping', title: 'Hand the map to the player', description: 'Gives the finished map to the player to look at in the game. Nothing is built before they say so.', inputSchema: obj({ map: MAP, summary: { type: 'string', description: 'A sentence or two for the player: what the order rests on and what is least sure' }, doubts: { type: 'array', items: obj({ hole: { type: 'integer' }, why: { type: 'string', description: 'Short, for the player: "its back tee can\'t be seen"' } }, ['hole', 'why']) } }, ['map', 'summary']) },
];

// deps: { dir: the courses' folder, Wrong: the error an assistant can put right, load, fetchPhoto, log }
export function mapTools({ dir, Wrong, load, fetchPhoto, log = () => {} }) {
  const image = (buf) => ({ type: 'image', data: Buffer.from(buf).toString('base64'), mimeType: 'image/jpeg' });
  const open = (key) => { const m = readMap(dir, key); if (!m) throw new Wrong('No such map: map_course gives its id. The player may have started over.'); return m; };
  const seen = (key) => { const ph = photo(dir, key); if (!ph) throw new Wrong('Its photo isn\'t here yet: call map_course first'); return ph; };
  const say = (s) => { const x = s.pts.map((p) => p[0]), y = s.pts.map((p) => p[1]), c = middle(s.pts); return `${s.id}: ${s.kind} at ${Math.round(c[0])}, ${Math.round(c[1])}, ${Math.round(Math.max(...x) - Math.min(...x))} x ${Math.round(Math.max(...y) - Math.min(...y))} m${s.sure < 0.7 && s.kind !== 'water' ? `, an edge shows on only ${Math.round(s.sure * 100)}% of it` : ''}`; };
  // (marks changed: an order made from the old ones doesn't hold, and the player's page waits again)
  const undone = (m) => { m.holes = null; m.state = 'open'; return m; };
  return {
    async map_course({ map }) {
      const key = map || latestMap(dir);
      if (!key) throw new Wrong('No course is open to be mapped. The player has to find it in the game\'s course builder and press "Map it with Claude".');
      open(key);
      await prepareMap(dir, key, { load, fetchPhoto, log });
      const m = open(key), ph = seen(key), list = sheets(ph);
      return { text: [`${m.name}${m.location ? `, ${m.location}` : ''}. Map id: ${key}. The photo covers ${Math.round(ph.w * ph.px)} x ${Math.round(ph.h * ph.px)} m; ${list.length} sheets of ${SHEET} m.`,
        m.shapes.length ? `Marked so far:\n${m.shapes.map(say).join('\n')}` : 'Nothing is marked yet.', m.card ? `The scorecard is in (${m.card.holes.length} holes).` : 'No scorecard yet.',
        ph.water.length ? `The map already has ${ph.water.length} pond${ph.water.length === 1 ? '' : 's'} or other water here: no need to mark those.` : 'The map has no water here: mark any pond.', METHOD].join('\n\n'), images: [image(overview(ph, m))] };
    },
    view_map_photo({ map, sheet, x, y, size_m: size, marks = true }) {
      const m = open(map), ph = seen(map);
      let s = Math.max(60, Math.min(800, +size || SHEET)), at;
      if (sheet) { const q = sheets(ph).find((v) => v.n === sheet); if (!q) throw new Wrong(`There are sheets 1 to ${sheets(ph).length}`); s = SHEET; at = [q.x, q.y]; }
      else if (fin(x) && fin(y)) at = [x - s / 2, y - s / 2];
      else throw new Wrong('Give a sheet, or x and y');
      const here = m.shapes.filter((q) => q.pts.some((p) => p[0] > at[0] && p[1] > at[1] && p[0] < at[0] + s && p[1] < at[1] + s));
      return { text: `${sheet ? `Sheet ${sheet}: ` : ''}x ${Math.round(at[0])} to ${Math.round(at[0] + s)}, y ${Math.round(at[1])} to ${Math.round(at[1] + s)}; ${r1(VIEW / s)} pixels a metre. ${here.length ? `Marked here:\n${here.map(say).join('\n')}` : 'Nothing marked here.'}`, images: [image(closeUp(ph, m, at[0], at[1], s, marks))] };
    },
    mark_shapes({ map, shapes = [], remove = [] }) {
      const m = open(map), ph = seen(map), done = [], bad = [], W = ph.w * ph.px, H = ph.h * ph.px;
      for (const id of remove) { const i = m.shapes.findIndex((s) => s.id === id); if (i < 0) bad.push(`${id}: no such mark`); else { m.shapes.splice(i, 1); done.push(`${id}: taken out`); } }
      shapes.forEach((q, n) => {
        const no = (why) => bad.push(`${n + 1} (${q?.id || q?.kind}): ${why}`);
        if (!KINDS[q?.kind]) return no('no such kind');
        const old = q.id ? m.shapes.find((s) => s.id === q.id) : null;
        if (q.id && !old) return no('no such mark to draw again');
        let pts = Array.isArray(q.points) ? q.points.filter((p) => fin(p?.[0]) && fin(p?.[1])) : Array.isArray(q.at) && q.width_m > 0 && q.length_m > 0 ? oval(q.at, q.width_m, q.length_m, q.turn_deg) : [];
        if (pts.length < 4) return no('needs at least 4 points, or at, width_m and length_m');
        if (pts.some((p) => p[0] < 0 || p[1] < 0 || p[0] > W || p[1] > H)) return no('goes off the photo');
        const [lo, hi] = AREA[q.kind], size = areaOf(pts);
        if (size < lo || size > hi) return no(`${Math.round(size)} square metres is no size for a ${q.kind}`);
        const c = middle(pts), twin = m.shapes.find((s) => s !== old && s.kind === q.kind && (inside(s.pts, c) || inside(pts, middle(s.pts))));
        if (twin && q.kind !== 'bunker') return no(`${twin.id} is marked there already: give its id to draw it again`);
        const s = q.kind === 'water' || q.as_drawn ? { pts: pts.map((p) => p.map(r1)), sure: q.kind === 'water' ? 1 : 0.5, hidden: [] } : snapped(ph, q.kind, pts);
        const id = old?.id || `${KINDS[q.kind]}${(m.next[q.kind] = (m.next[q.kind] || 0) + 1)}`, made = { id, kind: q.kind, ...s };
        if (old) Object.assign(old, made); else m.shapes.push(made);
        done.push(say(made));
      });
      if (done.length) writeMap(dir, map, undone(m));
      const n = (k) => m.shapes.filter((s) => s.kind === k).length;
      return [`${done.length ? done.join('\n') : 'Nothing was marked.'}`, ...(bad.length ? [`Not done:\n${bad.join('\n')}`] : []), `In all: ${n('green')} greens, ${n('tee')} tees, ${n('fairway')} fairways, ${n('bunker')} bunkers. Look at them with view_map_photo.`].join('\n\n');
    },
    set_scorecard({ map, source, holes, clubhouse }) {
      const m = open(map);
      if (!Array.isArray(holes) || !holes.length || holes.some((h) => !(h?.par >= 3 && h.par <= 6))) throw new Wrong('Every hole needs its par, 3 to 6');
      const card = holes.slice(0, 36).map((h) => ({ par: h.par, index: Number.isInteger(h.index) ? h.index : null, yards: (Array.isArray(h.yards) ? h.yards : []).filter((y) => y >= 40 && y <= 900).sort((a, b) => b - a).slice(0, 8) }));
      m.card = { source: String(source || '').slice(0, 300), holes: card };
      if (fin(clubhouse?.[0]) && fin(clubhouse?.[1])) m.club = clubhouse.map(r1);
      writeMap(dir, map, undone(m));
      const sum = card.reduce((a, h) => a + (h.yards[0] || 0), 0);
      return `The card: ${card.length} holes, par ${card.reduce((a, h) => a + h.par, 0)}${sum ? `, ${sum} yards from the back tees` : ', no lengths'}. Check both against what the card says in all.${m.club ? '' : ' Say where the clubhouse is too: the round starts and ends there.'}`;
    },
    order_holes({ map, fixed = [] }) {
      const m = open(map), ph = seen(map), of = (k) => m.shapes.filter((s) => s.kind === k);
      if (!m.card) throw new Wrong('Give the scorecard first (set_scorecard)');
      const set = {};
      for (const f of fixed) {
        if (!(f?.hole >= 1 && f.hole <= m.card.holes.length)) throw new Wrong(`The card has holes 1 to ${m.card.holes.length}`);
        for (const [id, k] of [[f.green, 'green'], [f.tee, 'tee'], ...(f.fairways || []).map((x) => [x, 'fairway'])]) if (id && !of(k).some((s) => s.id === id)) throw new Wrong(`Hole ${f.hole}: there is no ${k} ${id}`);
        set[f.hole] = { ...(f.green ? { green: f.green } : {}), ...(f.tee ? { tee: f.tee } : {}), ...(Array.isArray(f.fairways) ? { fairways: f.fairways } : {}) };
      }
      const r = orderHoles({ greens: of('green'), tees: of('tee'), fairways: of('fairway'), card: m.card.holes, club: m.club || null, fixed: set });
      if (r.error) throw new Wrong(r.error);
      const share = shareTees(r.holes, of('tee'), m.card.holes);
      m.holes = r.holes.map((h) => ({ ...h, line: h.line.map((p) => p.map(r1)), tees: Object.keys(share).filter((t) => share[t] === h.number) }));
      m.holes = withDoubts(m); m.spare = r.spare; m.state = 'open';
      draw(dir, map, m, ph);
      writeMap(dir, map, m);
      const lost = [...of('tee').filter((t) => !share[t.id]), ...of('fairway').filter((f) => !m.holes.some((h) => h.fairways.includes(f.id)))].map((s) => s.id);
      return { text: [m.holes.map((h) => { const c = m.card.holes[h.number - 1]; return `${h.number}. par ${c.par}: ${h.tee} to ${h.green}${h.fairways.length ? ` along ${h.fairways.join(' and ')}` : ', no fairway'}, ${h.yards} yd${c.yards[0] ? ` (card ${c.yards[0]})` : ''}, ${h.walk} m from the green before${h.other ? `; might be ${h.other}` : ''}${h.why ? ` [doubtful: ${h.why}]` : ''}`; }).join('\n'),
        r.spare.length ? `Greens left over: ${r.spare.join(', ')}. A practice green, or a hole with the wrong one.` : '', lost.length ? `Belonging to no hole: ${lost.join(', ')}.` : '',
        'Look at the picture: does it run like a course? Put right what you can tell with "fixed", or mark what\'s missing and order it again. Then finish_mapping.'].filter(Boolean).join('\n\n'), images: [image(fs.readFileSync(path.join(folder(dir, map), `review-${m.picture}.jpg`)))] };
    },
    finish_mapping({ map, summary, doubts = [] }) {
      const m = open(map), ph = seen(map);
      if (!m.holes) throw new Wrong('Put the holes in order first (order_holes)');
      for (const d of doubts) { const h = m.holes.find((q) => q.number === d?.hole); if (h && d.why) h.said = String(d.why).replace(/\s+/g, ' ').trim().slice(0, 120); }
      m.holes = withDoubts(m);
      m.summary = String(summary || '').replace(/\s+/g, ' ').trim().slice(0, 500);
      m.state = 'ready';
      draw(dir, map, m, ph);
      writeMap(dir, map, m);
      log(`${map}: mapped, ${m.holes.length} holes`);
      return 'The map waits for the player in the game. Tell them what to do next, in these steps: 1. In the game, open the course builder and pick this course: the map is on its card. 2. Look at the order of the holes. If two are the wrong way round, pick the right number beside one. If an outline or a tee is wrong, tell you here. 3. Press "Build it from this map". Say which holes are doubtful and why. Nothing is built until they press it.';
    },
  };
}
