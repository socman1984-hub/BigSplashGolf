// What the player's AI assistant can put up, change, move and take out on a course (lib/coursemcp.js,
// edit_course): buildings, fences, walls, roads and tracks (the game's structures.json, OTGStructures.cpp),
// bridges and the walls round a pond (its bridges.json, OTGBridges.cpp), and the outlines of greens,
// fairways, bunkers, tees and water (the course's own real.json, as the course editor saves them).
// The same files the game's two editors write, so what is put up here can be changed there.

import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { buildingKey, buildingTest, footprintInfo } from '../public/js/buildingtypes.js';
import { areaOf, crosses, middleOf, shared } from './courselots.js';

const fin = Number.isFinite, r1 = (v) => Math.round(v * 10) / 10, r2 = (v) => Math.round(v * 100) / 100, r4 = (v) => Math.round(v * 1e4) / 1e4;
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const turn = (deg) => r1(((deg % 360) + 360) % 360);
const newId = () => crypto.randomUUID().replace(/-/g, '').slice(0, 10);
const pair = (p) => Array.isArray(p) && p.length === 2 && p.every(fin);
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

// (sizes: FOTGPlacedBuilding::Limits, its medium one, MaxStoreys)
const KINDS = {
  house: { lo: 6, hi: 40, size: [15, 11], storeys: 3 }, clubhouse: { lo: 8, hi: 90, size: [36, 18], storeys: 3 }, garage: { lo: 3.5, hi: 20, size: [7, 7], storeys: 1 },
  shed: { lo: 2, hi: 12, size: [4.5, 3], storeys: 1 }, barn: { lo: 6, hi: 60, size: [12, 18], storeys: 1 }, shelter: { lo: 2, hi: 24, size: [6, 4.5], storeys: 1 },
  commercial: { lo: 6, hi: 110, size: [28, 18], storeys: 6 },
};
export const PUT_BUILDINGS = Object.keys(KINDS);
export const HOUSE_STYLES = ['any', 'Ranch', 'Colonial', 'CapeCod', 'Craftsman', 'Farmhouse', 'Modern', 'Cottage', 'SplitLevel'];
const LINES = {
  wood_fence: { kind: 'fence', look: 'wood', said: 'wooden post-and-rail fence' }, picket_fence: { kind: 'fence', look: 'picket', said: 'white picket fence' },
  chain_fence: { kind: 'fence', look: 'chain', said: 'chain-link fence' }, stone_wall: { kind: 'fence', look: 'stone', said: 'stone wall' },
  street: { kind: 'road', look: 'street', said: 'street', width: 6 }, main_road: { kind: 'road', look: 'main', said: 'main road', width: 8 }, drive: { kind: 'road', look: 'drive', said: 'drive', width: 3.2 },
  train_track: { kind: 'track', look: 'track', said: 'train track' }, stone_pond_wall: { pond: 'stone', said: 'stone wall along the water' }, wood_pond_wall: { pond: 'wood', said: 'wooden wall along the water' },
};
export const LINE_KINDS = Object.keys(LINES);
const lineName = (l) => Object.keys(LINES).find((k) => LINES[k].kind === l.kind && LINES[k].look === l.look) || l.kind;
export const BRIDGE_LOOKS = ['wood', 'stone', 'white', 'japanese'];
// (an outline's size in square metres)
const SHAPES = { green: [40, 5000], fairway: [60, 150000], bunker: [2, 8000], tee: [4, 4000], water: [10, 1000000] };
export const SHAPE_KINDS = Object.keys(SHAPES);

// ------------------------------------------------------------------ outlines

const segDist = (x, z, [ax, az], [bx, bz]) => { const dx = bx - ax, dz = bz - az, t = clamp(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz || 1), 0, 1); return Math.hypot(x - ax - dx * t, z - az - dz * t); };
const lineDist = (pts, x, z) => Math.min(...pts.slice(1).map((b, i) => segDist(x, z, pts[i], b)));
const inside = (pts, x, z) => buildingTest([{ pts }], 0)(x, z);
// (points along a line, no more than step apart)
const along = (pts, step) => pts.flatMap((a, i) => { const b = pts[i + 1]; if (!b) return [a]; const n = Math.max(1, Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1]) / step)); return Array.from({ length: n }, (_, k) => [a[0] + ((b[0] - a[0]) * k) / n, a[1] + ((b[1] - a[1]) * k) / n]); });
const axes = (yaw) => { const a = (yaw * Math.PI) / 180, f = [Math.sin(a), Math.cos(a)]; return { f, r: [f[1], -f[0]] }; };

// Where a drawn line runs along the edge of some water, or null where it doesn't (it only crosses it, or is
// too far off): drawn by eye, it cuts corners and stands a few metres out. near: how far off it may be, for
// most of it. { water, flow, runs: [[from, to], ...] metres round its outline, long, at(s), out(s): the way
// to dry land there }
export function alongWater(real, pts, near) {
  const line = along(pts, 1), drawn = pts.slice(1).reduce((n, q, i) => n + Math.hypot(q[0] - pts[i][0], q[1] - pts[i][1]), 0);
  if (drawn < 4) return null;
  let best = null;
  for (const w of real.features?.water || []) {
    if (w.hole || !(w.pts?.length >= 3)) continue;
    const P = same(w.pts[0], w.pts.at(-1)) ? w.pts.slice(0, -1) : w.pts, start = [0];
    P.forEach((p, i) => { const q = P[(i + 1) % P.length]; start.push(start[i] + Math.hypot(q[0] - p[0], q[1] - p[1])); });
    const hits = line.map(([x, z]) => {
      let hit = { d: Infinity, s: 0 };
      P.forEach((a, i) => {
        const b = P[(i + 1) % P.length], dx = b[0] - a[0], dz = b[1] - a[1], t = clamp(((x - a[0]) * dx + (z - a[1]) * dz) / (dx * dx + dz * dz || 1), 0, 1), d = Math.hypot(x - a[0] - dx * t, z - a[1] - dz * t);
        if (d < hit.d) hit = { d, s: start[i] + t * (start[i + 1] - start[i]) };
      });
      return hit;
    });
    const d = hits.map((h) => h.d).sort((a, b) => a - b), mid = d[Math.floor(d.length / 2)];
    if (mid > near || d[Math.floor(d.length * 0.85)] > 10 || (best && best.mid <= mid)) continue;
    best = { w, P, start, hits, mid };
  }
  if (!best) return null;
  const { w, P, start, hits } = best, L = start.at(-1), n = Math.max(8, Math.round(L)), cell = L / n, on = new Array(n).fill(false);
  // (the stretch of the edge between one spot and the next: round a cove the line cut across, but not
  // round the whole pond where it steps over a neck of land or a bridge)
  hits.forEach((h, i) => {
    if (!i || h.d > 10 || hits[i - 1].d > 10) return;
    const go = ((h.s - hits[i - 1].s + L * 1.5) % L) - L / 2;
    if (Math.abs(go) > 40) return;
    for (let k = 0; k <= Math.ceil(Math.abs(go) / cell); k++) on[Math.floor((((hits[i - 1].s + Math.sign(go) * Math.min(k * cell, Math.abs(go))) % L) + L) % L / cell) % n] = true;
  });
  const runs = [], first = on.indexOf(false);
  if (first < 0) runs.push([0, L]);
  else for (let k = 1, from = -1; k <= n; k++) {
    const yes = on[(first + k) % n];
    if (yes && from < 0) from = first + k;
    if (!yes && from >= 0) { if ((first + k - from) * cell >= 3) runs.push([from * cell, (first + k) * cell]); from = -1; }
  }
  const long = runs.reduce((m, [a, b]) => m + b - a, 0);
  if (long < Math.max(4, drawn * 0.5)) return null;
  const at = (s0) => { const s = ((s0 % L) + L) % L; let i = 0; while (i < P.length - 1 && start[i + 1] < s) i++; const a = P[i], b = P[(i + 1) % P.length], t = (s - start[i]) / (start[i + 1] - start[i] || 1); return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t]; };
  const out = (s) => { const a = at(s - 0.6), b = at(s + 0.6), d = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1, o = [(b[1] - a[1]) / d, -(b[0] - a[0]) / d], m = at(s); return inside(P, m[0] + o[0] * 0.5, m[1] + o[1] * 0.5) ? [-o[0], -o[1]] : o; };
  return { water: w, flow: !!w.flow, runs, long, round: L, at, out };
}
// A placed building's corners (FOTGPlacedBuilding::Footprint)
export function footprint(b) {
  const { f, r } = axes(b.yaw || 0), shape = b.shape?.length >= 3 ? b.shape : [[-0.5, 0.5], [0.5, 0.5], [0.5, -0.5], [-0.5, -0.5]];
  return shape.map(([p, q]) => [b.x + r[0] * p * b.width + f[0] * q * b.depth, b.z + r[1] * p * b.width + f[1] * q * b.depth]);
}
// A drawn outline as a building's middle, front, size and shape (FromOutline): the smallest rectangle round
// it, its front the side nearest to `facing`, or square to the longer side
export function fromOutline(pts0, facing) {
  const pts = pts0.length > 3 && same(pts0[0], pts0.at(-1)) ? pts0.slice(0, -1) : pts0;
  let best = null;
  pts.forEach((p, i) => {
    const q = pts[(i + 1) % pts.length], d = Math.hypot(q[0] - p[0], q[1] - p[1]);
    if (d < 1e-6) return;
    const u = [(q[0] - p[0]) / d, (q[1] - p[1]) / d], n = [-u[1], u[0]], a = pts.map((o) => o[0] * u[0] + o[1] * u[1]), b = pts.map((o) => o[0] * n[0] + o[1] * n[1]);
    const lo = [Math.min(...a), Math.min(...b)], hi = [Math.max(...a), Math.max(...b)], size = (hi[0] - lo[0]) * (hi[1] - lo[1]);
    if (!best || size < best.size - 1e-6) best = { size, u, n, lo, hi };
  });
  const { u, n, lo, hi } = best, mid = [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2], along = [hi[0] - lo[0], hi[1] - lo[1]];
  const x = u[0] * mid[0] + n[0] * mid[1], z = u[1] * mid[0] + n[1] * mid[1];
  // (the four ways it could face, each with the side across it)
  const ways = [[n, 0], [u, 1], [n.map((v) => -v), 0], [u.map((v) => -v), 1]].map(([w, side]) => ({ yaw: turn((Math.atan2(w[0], w[1]) * 180) / Math.PI), width: along[side], depth: along[1 - side] }));
  const off = (y) => Math.abs(((y - facing + 540) % 360) - 180);
  const w = fin(facing) ? ways.sort((a, b) => off(a.yaw) - off(b.yaw))[0] : along[0] >= along[1] ? ways[0] : ways[1];
  const { f, r } = axes(w.yaw), shape = pts.map((p) => [r4(((p[0] - x) * r[0] + (p[1] - z) * r[1]) / w.width), r4(((p[0] - x) * f[0] + (p[1] - z) * f[1]) / w.depth)]);
  return { x: r2(x), z: r2(z), yaw: w.yaw, width: r2(w.width), depth: r2(w.depth), ...(areaOf(shape) > 0.96 ? {} : { shape }) };
}
const overlap = (a, b) => a.some(([x, z]) => inside(b, x, z)) || b.some(([x, z]) => inside(a, x, z))
  || a.some((p, i) => b.some((q, j) => { const p2 = a[(i + 1) % a.length], q2 = b[(j + 1) % b.length], s = (o, m, n) => Math.sign((m[0] - o[0]) * (n[1] - o[1]) - (m[1] - o[1]) * (n[0] - o[0])); return s(p, p2, q) * s(p, p2, q2) < 0 && s(q, q2, p) * s(q, q2, p2) < 0; }));

// ------------------------------------------------------------------ bridges.json

export function openBridges(gameDir, id) {
  const dir = gameDir && path.join(gameDir, id);
  if (!dir || !fs.existsSync(path.join(dir, 'play.json'))) return null;
  const file = path.join(dir, 'bridges.json');
  const j = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8').replace(/^\uFEFF/, '')) : { version: 1, walls: 'stone' };
  if (!j || typeof j !== 'object' || Array.isArray(j)) throw new Error('bridges.json isn\'t what it should be');
  for (const k of ['bridges', 'wallsAdded', 'mapGone']) if (!Array.isArray(j[k])) j[k] = [];
  let map;
  return {
    j, changed: false,
    // the map's own bridges, as the game draws them: [{ pts: [end, end], width }]
    map() { return (map ??= drawnBridges(dir)); },
    save() {
      if (!this.changed) return;
      const out = { ...j };
      for (const k of ['wallsAdded', 'mapGone']) if (!out[k].length) delete out[k];
      fs.writeFileSync(`${file}.part`, JSON.stringify(out, null, '\t'));
      fs.renameSync(`${file}.part`, file);
      this.changed = false;
    },
  };
}
// The bridges in the model the course was built with, found as the game finds them
// (AOTGRuntimeCourse::SetMapBridges): where a path is a bridge on the map, and where one crosses water
function drawnBridges(dir) {
  const file = path.join(dir, 'props_bridge.glb');
  if (!fs.existsSync(file)) return [];
  const { x0, z1 } = JSON.parse(fs.readFileSync(path.join(dir, 'play.json'), 'utf8').replace(/^\uFEFF/, '')).heightmap;
  const buf = fs.readFileSync(file), n = buf.readUInt32LE(12), g = JSON.parse(buf.toString('utf8', 20, 20 + n)), bin = buf.subarray(28 + n);
  const read = (i, size) => {
    const a = g.accessors[i], v = g.bufferViews[a.bufferView], off = (v.byteOffset || 0) + (a.byteOffset || 0);
    const [wide, get] = { 5126: [4, 'readFloatLE'], 5125: [4, 'readUInt32LE'], 5123: [2, 'readUInt16LE'], 5121: [1, 'readUInt8'] }[a.componentType], step = v.byteStride || wide * size;
    return Array.from({ length: a.count }, (_, k) => Array.from({ length: size }, (_, m) => bin[get](off + k * step + m * wide)));
  };
  const tris = [];
  for (const p of (g.meshes || []).flatMap((m) => m.primitives)) {
    const at = read(p.attributes.POSITION, 3), ix = p.indices === undefined ? at.map((_, i) => i) : read(p.indices, 1).map((q) => q[0]);
    for (let t = 0; t + 2 < ix.length; t += 3) tris.push([at[ix[t]], at[ix[t + 1]], at[ix[t + 2]]]);
  }
  // (triangles that share a corner are one piece; pieces within half a metre of each other, one bridge)
  const up = new Map(), find = (k) => { while (up.get(k) !== k) { up.set(k, up.get(up.get(k))); k = up.get(k); } return k; };
  const keys = tris.map((t) => t.map((p) => { const k = p.map((v) => Math.round(v * 100)).join(); if (!up.has(k)) up.set(k, k); return k; }));
  for (const [a, b, c] of keys) { up.set(find(b), find(a)); up.set(find(c), find(a)); }
  const pieces = new Map();
  tris.forEach((t, i) => { const k = find(keys[i][0]); if (!pieces.has(k)) pieces.set(k, []); pieces.get(k).push(...t); });
  const near = (p, q) => [0, 1, 2].every((i) => p.lo[i] - 0.5 <= q.hi[i] && q.lo[i] - 0.5 <= p.hi[i]);
  let all = [...pieces.values()].map((pts) => ({ pts, lo: [0, 1, 2].map((i) => pts.reduce((m, p) => Math.min(m, p[i]), Infinity)), hi: [0, 1, 2].map((i) => pts.reduce((m, p) => Math.max(m, p[i]), -Infinity)) }));
  for (let was = -1; was !== all.length;) {
    was = all.length;
    const out = [];
    for (let p of all) {
      for (let i; (i = out.findIndex((q) => near(p, q))) >= 0;) { const [q] = out.splice(i, 1); p = { pts: q.pts.concat(p.pts), lo: p.lo.map((v, k) => Math.min(v, q.lo[k])), hi: p.hi.map((v, k) => Math.max(v, q.hi[k])) }; }
      out.push(p);
    }
    all = out;
  }
  return all.map(({ pts }) => {
    const P = pts.map((p) => [x0 + p[0], z1 - p[2]]), mx = P.reduce((s, p) => s + p[0], 0) / P.length, mz = P.reduce((s, p) => s + p[1], 0) / P.length;
    let xx = 0, xz = 0, zz = 0;
    for (const [x, z] of P) { xx += (x - mx) ** 2; xz += (x - mx) * (z - mz); zz += (z - mz) ** 2; }
    const a = 0.5 * Math.atan2(2 * xz, xx - zz), u = [Math.cos(a), Math.sin(a)];
    let lo = Infinity, hi = -Infinity, l = Infinity, h = -Infinity;
    for (const [x, z] of P) { const s = (x - mx) * u[0] + (z - mz) * u[1], t = (z - mz) * u[0] - (x - mx) * u[1]; lo = Math.min(lo, s); hi = Math.max(hi, s); l = Math.min(l, t); h = Math.max(h, t); }
    return { pts: [[mx + u[0] * lo, mz + u[1] * lo], [mx + u[0] * hi, mz + u[1] * hi]].map((p) => p.map(r2)), width: r2(h - l) };
  }).filter((b) => Math.hypot(b.pts[1][0] - b.pts[0][0], b.pts[1][1] - b.pts[0][1]) >= 1);
}
// (the same bridge, also once the game has saved it with its ends' heights)
const sameEnds = (p, q) => [[p.a, q.a], [p.b, q.b]].every(([m, n]) => Math.hypot(m[0] - n[0], m[1] - n[1]) < 0.1);
const sameWall = (p, q) => Math.hypot(p.ax - q.ax, p.az - q.az) < 0.1 && Math.hypot(p.bx - q.bx, p.bz - q.bz) < 0.1;
// The map's bridges that still stand (MapBridgeGone: taken out by a spot on them)
const mapBridges = (c) => { const B = c.spans(); return B ? B.map().filter((m) => !B.j.mapGone.some((g) => lineDist(m.pts, g.x, g.z) <= m.width / 2 + 1)) : []; };
// Whether one bridge stands over another: they cross, have the same ends, or half of one lies on the other
// (not two end to end, nor side by side). Each { pts: [end, end], width }
function overBridge(p, q) {
  const ends = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]), [a, b] = p.pts, [c, d] = q.pts;
  if (Math.min(ends(a, c) + ends(b, d), ends(a, d) + ends(b, c)) < 6) return true;
  const side = (o, u, v) => Math.sign((u[0] - o[0]) * (v[1] - o[1]) - (u[1] - o[1]) * (v[0] - o[0]));
  if (side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0) return true;
  const reach = (p.width + q.width) / 2, on = (m, n) => { const s = along(m.pts, 0.5); return s.filter(([x, z]) => lineDist(n.pts, x, z) < reach).length / s.length; };
  return on(p, q) >= 0.5 || on(q, p) >= 0.5;
}

// ------------------------------------------------------------------ what stands

const isGone = (S, key) => { const [kx, kz] = key.split(',').map(Number); return (S?.j.gone || []).some((k) => { const [x, z] = String(k).split(',').map(Number); return Math.abs(x - kx) <= 1 && Math.abs(z - kz) <= 1; }); };
// The map's buildings the game still draws
export const mapStanding = (c) => c.built().buildings.filter((b) => !isGone(c.structures(), buildingKey(b)));
// Every building there is, for the picture and the lists: [{ pts, type, put? }]
export const standing = (c) => [...mapStanding(c), ...(c.structures()?.j.buildings || []).map((b) => ({ pts: footprint(b), type: b.type, put: b }))];
// Fences, roads and bridges put up, as strips for the picture
export function strips(c) {
  const wide = (pts, half, colour) => pts.slice(1).map((b, i) => {
    const a = pts[i], d = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1, n = [(-(b[1] - a[1]) / d) * half, ((b[0] - a[0]) / d) * half];
    return { colour, pts: [[a[0] + n[0], a[1] + n[1]], [b[0] + n[0], b[1] + n[1]], [b[0] - n[0], b[1] - n[1]], [a[0] - n[0], a[1] - n[1]]] };
  });
  return [...(c.structures()?.j.lines || []).flatMap((l) => wide(l.pts, l.kind === 'road' ? l.width / 2 : 0.9, [200, 90, 255])), ...(c.spans()?.j.bridges || []).flatMap((b) => wide([b.a, b.b], (b.width || 2.6) / 2, [255, 80, 160]))];
}
export const linesSaid = (c) => [
  ...(c.structures()?.j.lines || []).map((l) => ({ line: lineName(l), ...(l.kind === 'road' ? { width_m: l.width } : {}), points: l.pts.map((p) => p.map(r1)) })),
  ...(c.spans()?.j.wallsAdded || []).map((w) => ({ line: `${w.look || 'stone'}_pond_wall`, points: [[r1(w.ax), r1(w.az)], [r1(w.bx), r1(w.bz)]] })),
];
export const bridgesSaid = (c) => [
  ...(c.spans()?.j.bridges || []).map((b) => ({ from: [r1(b.a[0]), r1(b.a[1])], to: [r1(b.b[0]), r1(b.b[1])], look: b.look || 'wood', arch: b.shape === 'arch', rails: b.rails !== false, width_m: r1(b.width || 2.6) })),
  ...mapBridges(c).map((p) => ({ from_the_map: true, from: p.pts[0].map(r1), to: p.pts.at(-1).map(r1), width_m: r1(p.width) })),
];

// ------------------------------------------------------------------ the changes

// Wrong: the error whose words go back to the assistant; shapeAt: what of the course a spot lies on
export function builder({ Wrong, shapeAt }) {
  const at = (x, z) => `(${r1(x)}, ${r1(z)})`;
  const store = (s, what) => { if (!s) throw new Wrong(`This course isn't in the game yet: ${what} go on the game's copy of it`); return s; };
  const outline = (ch, on, lo, hi, what) => {
    if (!Array.isArray(ch.points) || ch.points.length < lo || ch.points.length > hi || !ch.points.every(pair)) throw new Wrong(`${what}: points must be ${lo} to ${hi} [x, z] pairs`);
    if (!ch.points.every(([x, z]) => on(x, z))) throw new Wrong(`${what}: part of it is off the course`);
    return ch.points.map((p) => p.map(r2));
  };

  // A building put up, or - with x, z on one that is there, the map's or one put up - changed, moved or taken out
  function putBuilding(c, ch, p, un, on) {
    const S = store(c.structures(), 'buildings'), said = (b) => (b.type.startsWith('mod:') ? b.type.split('/').pop().replace(/_/g, ' ') : b.type);
    const placed = p && (S.j.buildings.find((b) => inside(footprint(b), p.x, p.z)) || S.j.buildings.map((b) => ({ b, d: Math.hypot(b.x - p.x, b.z - p.z) })).filter((o) => o.d < 3 && (ch.remove || ch.to)).sort((a, b) => a.d - b.d)[0]?.b);
    const map = p && !placed && mapStanding(c).find((b) => inside(b.pts, p.x, p.z));
    if (ch.to !== undefined && !pair(ch.to)) throw new Wrong('to must be [x, z]: where its middle goes');
    if ((ch.remove || ch.to) && !placed && !map) throw new Wrong(p ? `no building at ${at(p.x, p.z)}` : 'x and z must be on the building');
    if (ch.remove) {
      if (placed) { S.j.buildings = S.j.buildings.filter((b) => b !== placed); un.unplaced = placed; } else { un.gone = buildingKey(map); (S.j.gone ||= []).push(un.gone); }
      S.changed = true;
      return `the ${said(placed || map)} at ${at(p.x, p.z)} taken out`;
    }
    const mod = placed?.type.startsWith('mod:') && !ch.building, asked = ch.building === 'porch' ? 'shelter' : ch.building;
    if (asked !== undefined && !KINDS[asked]) throw new Wrong(`building must be one of ${PUT_BUILDINGS.join(', ')}`);
    const type = asked || placed?.type || (map?.type === 'porch' ? 'shelter' : map?.type);
    if (!type) throw new Wrong(p ? `nothing stands at ${at(p.x, p.z)}: say what goes there (building)` : 'a new building needs building, and x and z or points');
    if (ch.facing_deg !== undefined && !fin(ch.facing_deg)) throw new Wrong('facing_deg must be a number');
    const K = KINDS[type], both = fin(ch.width_m) && fin(ch.depth_m);
    let b;
    if (Array.isArray(ch.points) && mod) throw new Wrong('a model keeps its own outline: give facing_deg, width_m or to');
    if (Array.isArray(ch.points)) {
      const pts = outline(ch, on, 3, 60, 'the building\'s outline');
      if (crosses(pts)) throw new Wrong('that outline crosses itself: give the corners in order round it');
      b = fromOutline(pts, ch.facing_deg);
    } else if (placed) {
      b = { x: placed.x, z: placed.z, yaw: placed.yaw || 0, width: placed.width, depth: placed.depth, ...(placed.shape && !(placed.type.startsWith('mod:') && !mod) ? { shape: placed.shape } : {}) };
      if (fin(ch.facing_deg)) b.yaw = turn(ch.facing_deg);
    } else if (map) {
      b = fromOutline(map.pts, ch.facing_deg);
      if (both) { delete b.shape; if (fin(ch.facing_deg)) b.yaw = turn(ch.facing_deg); }
    } else {
      if (!p) throw new Wrong('a new building needs x and z, or points');
      b = { x: r2(p.x), z: r2(p.z), yaw: turn(ch.facing_deg || 0), width: K.size[0], depth: K.size[1] };
    }
    if (mod) {
      if (ch.width_m !== undefined) { if (!(ch.width_m >= 0.05 && ch.width_m <= 200)) throw new Wrong('width_m must be 0.05 to 200'); b.depth = r2((b.depth * ch.width_m) / b.width); b.width = r2(ch.width_m); }
      else if (ch.depth_m !== undefined) throw new Wrong('a model keeps its proportions: give width_m alone');
      if (ch.storeys !== undefined || ch.style !== undefined) throw new Wrong('storeys and style are for the game\'s own buildings: this is a model');
    } else {
      for (const [k, side] of [['width_m', 'width'], ['depth_m', 'depth']]) {
        if (ch[k] === undefined) b[side] = clamp(b[side], K.lo, K.hi);
        else if (!(fin(ch[k]) && ch[k] >= K.lo && ch[k] <= K.hi)) throw new Wrong(`${k} of a ${type} must be ${K.lo} to ${K.hi}`);
        else b[side] = r2(ch[k]);
      }
      if (ch.storeys !== undefined && !(Number.isInteger(ch.storeys) && ch.storeys >= 1 && ch.storeys <= K.storeys)) throw new Wrong(`storeys of a ${type} must be 1${K.storeys > 1 ? ` to ${K.storeys}` : ''}`);
      if (ch.style !== undefined && (type !== 'house' || !HOUSE_STYLES.includes(ch.style))) throw new Wrong(type === 'house' ? `style must be one of ${HOUSE_STYLES.join(', ')}` : 'style is for a house');
    }
    if (ch.to) { b.x = r2(ch.to[0]); b.z = r2(ch.to[1]); }
    const was = placed && !placed.type.startsWith('mod:') ? placed : null;
    const storeys = K?.storeys > 1 ? ch.storeys ?? Math.min(was?.storeys || 0, K.storeys) : 0, style = type !== 'house' ? '' : ch.style !== undefined ? (ch.style === 'any' ? '' : ch.style) : was?.style || '';
    const item = mod ? { ...placed, ...b } : { id: placed?.id || newId(), type, x: b.x, z: b.z, yaw: b.yaw, width: b.width, depth: b.depth, ...(storeys ? { storeys } : {}), seed: was?.seed || 1 + crypto.randomInt(1e6), ...(style ? { style } : {}), ...(b.shape ? { shape: b.shape } : {}) };
    if (placed && same({ ...placed, storeys: placed.storeys || 0 }, { ...item, storeys: item.storeys || 0 })) throw new Wrong(`the ${said(placed)} at ${at(p.x, p.z)} is that already`);
    // (where it goes: a building changed where it stands, no bigger, is left where the map or the player had it)
    const now = footprint(item), before = placed ? footprint(placed) : map?.pts;
    if (!now.every(([x, z]) => on(x, z))) throw new Wrong('part of it would be off the course');
    if (!before || now.some(([x, z]) => !buildingTest([{ pts: before }], 1)(x, z))) {
      const over = [[item.x, item.z], ...along([...now, now[0]], 2)].map(([x, z]) => (before && inside(before, x, z) ? null : shapeAt(c, x, z))).find(Boolean);
      if (over) throw new Wrong(`it would stand on a ${over}`);
      const other = standing(c).find((q) => q.put !== (placed || 0) && q !== map && !q.put?.object && overlap(q.pts, now));
      if (other) { const f = footprintInfo(other.pts); throw new Wrong(`a ${said(other)} stands there already: give x and z on it ${at(f.cx, f.cz)} to change it`); }
    }
    if (placed) { S.j.buildings = S.j.buildings.map((q) => (q === placed ? item : q)); un.unplaced = placed; } else S.j.buildings.push(item);
    un.placed = item.id;
    if (map) { un.gone = buildingKey(map); (S.j.gone ||= []).push(un.gone); }
    S.changed = true;
    const what = `${storeys ? `${['one', 'two', 'three', 'four', 'five', 'six'][storeys - 1]}-storey ` : ''}${style ? `${style.replace(/(.)([A-Z])/g, '$1 $2')} ` : ''}${said(item)}`, size = `${r1(item.width)} x ${r1(item.depth)} m, its front facing ${r1(item.yaw)} degrees`;
    if (!placed && !map) return `a ${what} put up at ${at(item.x, item.z)}, ${size}`;
    return `the ${said(placed || map)} at ${at(p.x, p.z)} ${ch.to ? `moved to ${at(item.x, item.z)}: ` : 'is now '}a ${what}, ${size}`;
  }

  // A line that runs along a pond as the game's own walls there: they stand on the water's edge as it's drawn,
  // the bank shaped to them. In pieces, as each goes the shorter way round from one end to the other
  function wallPond(c, A, look, un) {
    const B = store(c.spans(), 'walls'), add = [];
    for (const [from, to] of A.runs) {
      const n = Math.max(1, Math.ceil((to - from) / Math.min(150, A.round * 0.4)));
      for (let i = 0; i < n; i++) {
        const [a, b] = [i, i + 1].map((k) => A.at(from + ((to - from) * k) / n).map(r2)), w = { ax: a[0], az: a[1], bx: b[0], bz: b[1], look };
        if (!B.j.wallsAdded.some((q) => sameWall(q, w))) add.push(w);
      }
    }
    if (!add.length) throw new Wrong('that stretch of the water\'s edge has a wall already');
    B.j.wallsAdded.push(...add); B.changed = true; un.walls = add;
    return `a ${look === 'wood' ? 'wooden' : 'stone'} wall ${Math.round(A.long)} m long on the water's edge, from ${at(add[0].ax, add[0].az)} to ${at(add.at(-1).bx, add.at(-1).bz)} (moved onto the edge itself; where the game has a wall already, there is no second one)`;
  }

  // A fence, wall, road or track along points, or - with x, z by one put up - changed or taken out
  function putLine(c, ch, p, un, on) {
    const S = store(c.structures(), 'fences and roads'), B = store(c.spans(), 'walls'), W = LINES[ch.line];
    if (ch.line !== undefined && !W) throw new Wrong(`line must be one of ${LINE_KINDS.join(', ')}`);
    const had = p && [
      ...S.j.lines.map((l) => ({ l, d: lineDist(l.pts, p.x, p.z) - (l.kind === 'road' ? l.width / 2 : 0) })),
      ...B.j.wallsAdded.map((w) => ({ w, d: Math.min(Math.hypot(w.ax - p.x, w.az - p.z), Math.hypot(w.bx - p.x, w.bz - p.z)) - 10 })),
    ].filter((o) => o.d <= 5).sort((a, b) => a.d - b.d)[0];
    if (p && !had) throw new Wrong(`no fence, wall or road put up within 5 m of ${at(p.x, p.z)}: leave x and z out for a new one`);
    const take = () => {
      if (had?.l) { S.j.lines = S.j.lines.filter((l) => l !== had.l); un.lineWas = had.l; S.changed = true; }
      if (had?.w) { B.j.wallsAdded = B.j.wallsAdded.filter((w) => w !== had.w); un.wallWas = had.w; B.changed = true; }
    };
    const wasSaid = had && (had.w ? 'wall along the water' : LINES[lineName(had.l)]?.said || had.l.kind);
    if (ch.remove) {
      if (!had) throw new Wrong('remove needs x and z on it');
      take();
      return `the ${wasSaid} at ${at(p.x, p.z)} taken out`;
    }
    const L = W || (had?.l && LINES[lineName(had.l)]) || (had?.w && LINES[`${had.w.look || 'stone'}_pond_wall`]);
    if (!L) throw new Wrong('say which line: ' + LINE_KINDS.join(', '));
    if (!Array.isArray(ch.points) && (!had || !!had.w !== !!L.pond)) throw new Wrong('points: where it runs');
    const pts = Array.isArray(ch.points) ? outline(ch, on, 2, 60, `the ${L.said}`) : had.l ? had.l.pts : [[had.w.ax, had.w.az], [had.w.bx, had.w.bz]];
    const long = pts.slice(1).reduce((n, q, i) => n + Math.hypot(q[0] - pts[i][0], q[1] - pts[i][1]), 0);
    if (long < 1) throw new Wrong('that is less than a metre long');
    if (L.pond) {
      // (drawn with points between: the way they go, which may be the longer one)
      const A = pts.length > 2 && !had && alongWater(c.real, pts, 6);
      if (A && !A.flow) return wallPond(c, A, L.pond, un);
      const ends = [pts[0], pts.at(-1)], ponds = (c.real.features?.water || []).filter((w) => !w.hole && w.pts?.length >= 3);
      if (!ponds.some((w) => ends.every(([x, z]) => lineDist([...w.pts, w.pts[0]], x, z) <= 12))) throw new Wrong('both ends must be at the edge of the same pond');
      const w = { ax: ends[0][0], az: ends[0][1], bx: ends[1][0], bz: ends[1][1], look: L.pond };
      if (B.j.wallsAdded.some((q) => sameWall(q, w) && q.look === w.look)) throw new Wrong('that wall is there already');
      take();
      B.j.wallsAdded.push(w); B.changed = true; un.wall = w;
      return `a ${L.said} from ${at(w.ax, w.az)} to ${at(w.bx, w.bz)}, following its edge${had ? `, in place of the ${wasSaid}` : ''}`;
    }
    // (a stone wall beside a pond is the pond's: on its edge, not near it)
    const A = L === LINES.stone_wall && !had && alongWater(c.real, pts, 3);
    if (A && !A.flow) return wallPond(c, A, 'stone', un);
    const keepOff = L.kind === 'fence' ? ['green', 'tee', 'bunker'] : ['green', 'tee', 'bunker', 'water'], on2 = along(pts, 2).map(([x, z]) => shapeAt(c, x, z, keepOff)).find(Boolean);
    if (on2) throw new Wrong(`it would run over a ${on2}`);
    const width = L.kind !== 'road' ? undefined : ch.width_m ?? (had?.l?.look === L.look ? had.l.width : L.width);
    if (width !== undefined && !(width >= 2.5 && width <= 16)) throw new Wrong('width_m of a road must be 2.5 to 16');
    const item = { id: had?.l?.id || newId(), kind: L.kind, look: L.look, ...(width ? { width: r2(width), lines: L.look !== 'drive' } : {}), pts };
    if (S.j.lines.some((l) => l.kind === item.kind && l.look === item.look && same(l.pts, pts) && (!width || l.width === item.width))) throw new Wrong('that is there already');
    take();
    S.j.lines.push(item); S.changed = true; un.line = item.id;
    return had ? `the ${wasSaid} at ${at(p.x, p.z)} is now a ${L.said} ${Math.round(long)} m long` : `a ${L.said} ${Math.round(long)} m long, from ${at(...pts[0])} to ${at(...pts.at(-1))}`;
  }

  // A bridge from bank to bank, or - with x, z on one - changed or taken out. Its ends stand on the ground:
  // the game knows how high that is (OTGCourseBridges.cpp), so only where they are is said
  function putBridge(c, ch, p, un, on) {
    const B = store(c.spans(), 'bridges');
    const had = p && B.j.bridges.map((b) => ({ b, d: segDist(p.x, p.z, b.a, b.b) })).filter((o) => o.d <= 5).sort((a, b) => a.d - b.d)[0]?.b;
    const map = p && !had && mapBridges(c).find((q) => lineDist(q.pts, p.x, p.z) <= 5);
    if (p && !had && !map) throw new Wrong(`no bridge within 5 m of ${at(p.x, p.z)}: leave x and z out for a new one`);
    const middle = ({ pts: [a, b] }) => ({ x: r2((a[0] + b[0]) / 2), z: r2((a[1] + b[1]) / 2) });
    const take = () => {
      if (had) { B.j.bridges = B.j.bridges.filter((b) => b !== had); un.bridgeWas = had; }
      if (map) { un.bridgeGone = middle(map); B.j.mapGone.push(un.bridgeGone); }
      B.changed = true;
    };
    if (ch.remove) {
      if (!p) throw new Wrong('remove needs x and z on the bridge');
      take();
      return `the bridge at ${at(p.x, p.z)} taken out`;
    }
    const a = ch.from_end ?? had?.a.slice(0, 2) ?? map?.pts[0], b = ch.to_end ?? had?.b.slice(0, 2) ?? map?.pts.at(-1);
    if (!pair(a) || !pair(b)) throw new Wrong('a bridge needs from_end and to_end: [x, z] on each bank');
    for (const q of [a, b]) {
      if (!on(...q)) throw new Wrong(`${at(...q)} is off the course`);
      const over = (ch.from_end || ch.to_end) && shapeAt(c, q[0], q[1], ['water', 'bunker']);
      if (over) throw new Wrong(`the end at ${at(...q)} is in the ${over}: put it on the bank`);
    }
    const span = Math.hypot(a[0] - b[0], a[1] - b[1]), look = ch.look ?? had?.look ?? 'wood';
    if (span < 1.5 || span > 120) throw new Wrong(`it would be ${r1(span)} m long: 1.5 to 120`);
    if (!BRIDGE_LOOKS.includes(look)) throw new Wrong(`look must be one of ${BRIDGE_LOOKS.join(', ')}`);
    const arch = look === 'japanese' || (ch.arch ?? had?.shape === 'arch'), width = ch.width_m ?? had?.width ?? 2.6;
    if (!(width >= 1.2 && width <= 6)) throw new Wrong('width_m of a bridge must be 1.2 to 6');
    const item = { a: a.map(r2), b: b.map(r2), ground: true, shape: arch ? 'arch' : 'flat', rails: look === 'japanese' || (ch.rails ?? had?.rails ?? true), look, width: r2(width), rise: r2(had && had.shape === 'arch' && arch ? had.rise : clamp(span * 0.1, 0.5, 3)) };
    // (any bridge it would stand over goes, one put up before or the map's own)
    const as = (q) => ({ pts: [q.a.slice(0, 2), q.b.slice(0, 2)], width: q.width || 2.6 });
    const under = B.j.bridges.filter((q) => q !== had && overBridge(as(item), as(q))), mapUnder = mapBridges(c).filter((q) => q !== map && overBridge(as(item), q)), n = under.length + mapUnder.length;
    if (!had && !map && !mapUnder.length && under.length === 1 && ['shape', 'rails', 'look', 'width'].every((k) => under[0][k] === item[k]) && sameEnds(under[0], item)) throw new Wrong('that very bridge is there already');
    if (!n && had && sameEnds(had, item) && ['shape', 'rails', 'look', 'width'].every((k) => had[k] === item[k])) throw new Wrong('that bridge is that already');
    take();
    if (under.length) { B.j.bridges = B.j.bridges.filter((q) => !under.includes(q)); un.bridgesWas = under; }
    if (mapUnder.length) { un.bridgesGone = mapUnder.map(middle); B.j.mapGone.push(...un.bridgesGone); }
    B.j.bridges.push(item); un.bridge = item;
    return `${p ? `the bridge at ${at(p.x, p.z)} is now a` : 'a'} ${look === 'japanese' ? 'stone arch' : `${look}${look === 'white' ? ' wooden' : ''}`}${arch && look !== 'japanese' ? ' arched' : ''} footbridge ${r1(span)} m long and ${r1(width)} m wide, from ${at(...a)} to ${at(...b)}${n ? ` (the ${n > 1 ? `${n} bridges` : 'bridge'} it stood over taken out)` : ''}`;
  }

  // The outline of a green, fairway, bunker, tee or pond: a new one, or one that is there drawn again or taken out
  function setShape(c, ch, p, un, on) {
    const kind = ch.shape, F = (c.real.features ||= {});
    if (!SHAPES[kind]) throw new Wrong(`shape must be one of ${SHAPE_KINDS.join(', ')}`);
    const list = (F[kind] ||= []), open = list.filter((f) => !f.hole && f.pts?.length >= 3);
    const was = p && (open.find((f) => inside(f.pts, p.x, p.z)) || open.map((f) => ({ f, d: lineDist([...f.pts, f.pts[0]], p.x, p.z) })).filter((o) => o.d < 8).sort((a, b) => a.d - b.d)[0]?.f);
    if (p && !was) throw new Wrong(`no ${kind} at ${at(p.x, p.z)}: leave x and z out to draw a new one`);
    // (a hole's pins have to stay on its green)
    const pins = kind !== 'green' || !was ? [] : (c.data.Holes || []).flatMap((h) => [...(h.Pins || []), ...(h.Tees || []).filter((t) => t.TeeType === 'GreenCenterPoint')].map((q) => q.Position).filter((q) => q && fin(q.x) && fin(q.z) && inside(was.pts, q.x, q.z)).map((q) => ({ n: h.HoleNumber, x: q.x, z: q.z })));
    if (ch.remove) {
      if (!was) throw new Wrong('remove needs x and z on it');
      if (pins.length) throw new Wrong(`that is hole ${pins[0].n}'s green: it can't be taken out`);
      F[kind] = list.filter((f) => f !== was);
      un.shape = { kind, was, now: null };
      return `the ${kind === 'water' ? 'water' : kind} at ${at(p.x, p.z)}, ${Math.round(areaOf(was.pts))} square metres, taken out`;
    }
    const pts = outline(ch, on, 3, 200, `the ${kind}'s outline`), size = areaOf(pts), [lo, hi] = SHAPES[kind], m = middleOf(pts);
    if (crosses(pts)) throw new Wrong('that outline crosses itself: give the corners in order round it');
    if (size < lo || size > hi) throw new Wrong(`that is ${Math.round(size)} square metres: a ${kind} is ${lo} to ${hi}`);
    const lost = pins.find((q) => !inside(pts, q.x, q.z));
    if (lost) throw new Wrong(`hole ${lost.n} has a pin or its middle at ${at(lost.x, lost.z)}: the green must still hold it`);
    const other = open.find((f) => f !== was && shared(f.pts, pts, inside) > 0.3);
    if (other) { const q = middleOf(other.pts); throw new Wrong(`there is a ${kind} there already: give x and z on it ${at(q.x, q.z)} to draw it again`); }
    if (was && shared(was.pts, pts, inside) > 0.97) throw new Wrong(`that ${kind} is that shape already`);
    const now = { ...(was || { hole: false }), pts, src: 'user', ...(kind === 'bunker' ? { fit: 'user' } : {}) };
    if (was) { now.orig = was.orig || was.pts; if (kind === 'bunker') delete now.osm; }
    F[kind] = was ? list.map((f) => (f === was ? now : f)) : [...list, now];
    un.shape = { kind, was: was || null, now };
    return was ? `the ${kind} at ${at(p.x, p.z)} drawn again: ${Math.round(size)} square metres, was ${Math.round(areaOf(was.pts))}` : `a ${kind} at ${at(m.x, m.z)}, ${Math.round(size)} square metres`;
  }

  // One of those changes the other way round: whether it was one
  function takeBack(c, u) {
    if (u.shape) {
      const { kind, was, now } = u.shape, list = (c.real.features ||= {})[kind] || [], i = now ? list.findIndex((f) => same(f.pts, now.pts)) : -1;
      if (now && i < 0) throw new Wrong(`That ${kind} is no longer on the course, or was changed since`);
      if (i >= 0) list.splice(i, 1, ...(was ? [was] : [])); else list.push(was);
      c.real.features[kind] = list;
      return true;
    }
    if (u.line || u.lineWas) {
      const S = c.structures();
      if (!S) return true;
      S.j.lines = S.j.lines.filter((l) => l.id !== u.line);
      if (u.lineWas && !S.j.lines.some((l) => l.id === u.lineWas.id)) S.j.lines.push(u.lineWas);
      S.changed = true;
      if (!u.wallWas && !u.wall) return true;
    }
    if (u.wall || u.walls || u.wallWas || u.bridge || u.bridgeWas || u.bridgeGone) {
      const B = c.spans();
      if (!B) return true;
      if (u.wall) B.j.wallsAdded = B.j.wallsAdded.filter((w) => !sameWall(w, u.wall));
      if (u.walls) B.j.wallsAdded = B.j.wallsAdded.filter((w) => !u.walls.some((q) => sameWall(w, q)));
      if (u.wallWas) B.j.wallsAdded.push(u.wallWas);
      if (u.bridge) B.j.bridges = B.j.bridges.filter((b) => !sameEnds(b, u.bridge));
      B.j.bridges.push(...[u.bridgeWas, ...(u.bridgesWas || [])].filter(Boolean));
      for (const o of [u.bridgeGone, ...(u.bridgesGone || [])].filter(Boolean)) B.j.mapGone = B.j.mapGone.filter((g) => Math.hypot(g.x - o.x, g.z - o.z) > 0.1);
      B.changed = true;
      return true;
    }
    return false;
  }
  return { put_building: putBuilding, put_line: putLine, put_bridge: putBridge, set_shape: setShape, wallPond, takeBack };
}
