// The players' own 3D models in the game's mods folder (Documents/Big Splash Golf/Mods/<mod>/buildings and
// objects, docs/modding.md), and what a course has put up in the game: its structures.json, which the
// game's Structures tab and course editor write too (OTGStructures.cpp). For the assistant's tools
// (lib/coursemcp.js), which put models up on a course and take them down.
//
// Sizes are worked out as the game does (OTGMods.cpp ReadThings): the model's own metres, or what the
// mod's mod.json says of it.

import fs from 'node:fs';
import path from 'node:path';

const fin = Number.isFinite, clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const readJson = (f) => JSON.parse(fs.readFileSync(f, 'utf8').replace(/^\uFEFF/, ''));
const listDir = (d) => { try { return fs.readdirSync(d, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name)); } catch { return []; } };

// A .glb's JSON chunk alone (the shapes and pictures after it aren't read)
function glbJson(file) {
  const fd = fs.openSync(file, 'r');
  try {
    const head = Buffer.alloc(20);
    if (fs.readSync(fd, head, 0, 20, 0) < 20 || head.readUInt32LE(0) !== 0x46546c67 || head.readUInt32LE(16) !== 0x4e4f534a) throw new Error('not a .glb');
    const n = head.readUInt32LE(12);
    if (n > 20e6) throw new Error('too large');
    const b = Buffer.alloc(n);
    fs.readSync(fd, b, 0, n, 20);
    return JSON.parse(b.toString('utf8'));
  } finally { fs.closeSync(fd); }
}
// (4 x 4, column by column, as glTF has them)
const times = (a, b) => Array.from({ length: 16 }, (_, i) => { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + (i % 4)] * b[(i >> 2) * 4 + k]; return s; });
function local(n) {
  if (n.matrix?.length === 16) return n.matrix;
  const [x, y, z, w] = n.rotation || [0, 0, 0, 1], [a, b, c] = n.scale || [1, 1, 1], [tx, ty, tz] = n.translation || [0, 0, 0];
  return [(1 - 2 * (y * y + z * z)) * a, 2 * (x * y + z * w) * a, 2 * (x * z - y * w) * a, 0,
    2 * (x * y - z * w) * b, (1 - 2 * (x * x + z * z)) * b, 2 * (y * z + x * w) * b, 0,
    2 * (x * z + y * w) * c, 2 * (y * z - x * w) * c, (1 - 2 * (x * x + y * y)) * c, 0, tx, ty, tz, 1];
}
// Its size in metres, turned about its upright: { w (across the front), d, h }
export function glbSize(file, turn = 0) {
  const g = glbJson(file), lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
  const A = (turn * Math.PI) / 180, C = Math.cos(A), S = Math.sin(A);
  const visit = (i, m, depth) => {
    const n = g.nodes?.[i];
    if (!n || depth > 64) return;
    const M = times(m, local(n));
    for (const p of g.meshes?.[n.mesh]?.primitives || []) {
      const a = g.accessors?.[p.attributes?.POSITION];
      if (!(a?.min?.length === 3 && a?.max?.length === 3)) continue;
      for (let k = 0; k < 8; k++) {
        const v = [0, 1, 2].map((q) => (k & (1 << q) ? a.max[q] : a.min[q]));
        const [x, y, z] = [0, 1, 2].map((q) => M[q] * v[0] + M[4 + q] * v[1] + M[8 + q] * v[2] + M[12 + q]);
        [x * C - z * S, y, x * S + z * C].forEach((c, q) => { lo[q] = Math.min(lo[q], c); hi[q] = Math.max(hi[q], c); });
      }
    }
    for (const c of n.children || []) visit(c, M, depth + 1);
  };
  const roots = g.scenes?.[g.scene ?? 0]?.nodes || (g.nodes || []).map((_, i) => i);
  for (const r of roots) visit(r, [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1], 0);
  if (!fin(lo[0])) throw new Error('nothing in it');
  return { w: hi[0] - lo[0], h: hi[1] - lo[1], d: hi[2] - lo[2] };
}

// What the game would have trouble with: { triangles, packed } (packed: compressed in a way it can't read)
export function glbWeight(file) {
  const g = glbJson(file), count = new Map();
  for (const [i, m] of (g.meshes || []).entries()) count.set(i, (m.primitives || []).reduce((n, p) => n + (g.accessors?.[p.indices ?? p.attributes?.POSITION]?.count || 0) / 3, 0));
  return {
    triangles: Math.round((g.nodes || []).reduce((n, q) => n + (count.get(q.mesh) || 0), 0)),
    packed: (g.extensionsRequired || []).filter((e) => /draco|meshopt|quantization/i.test(e)),
  };
}

// Every model to put up: [{ model, name, mod, object, solid, width, depth, height }] (metres)
export function modModels(modsDir) {
  const out = [];
  for (const m of modsDir ? listDir(modsDir) : []) {
    if (!m.isDirectory()) continue;
    let about = {};
    try { about = readJson(path.join(modsDir, m.name, 'mod.json')) || {}; } catch { /* it needn't have one */ }
    const said = Object.fromEntries(Object.entries(about.models || {}).map(([k, v]) => [k.toLowerCase().replace(/\.glb$/, ''), v || {}]));
    for (const kind of ['buildings', 'objects']) {
      for (const f of listDir(path.join(modsDir, m.name, kind))) {
        if (!f.isFile() || !/\.glb$/i.test(f.name)) continue;
        const key = f.name.slice(0, -4).toLowerCase(), model = `mod:${m.name}/${key}`, s = said[key] || {};
        if (out.some((q) => q.model === model)) continue;
        try {
          const z = glbSize(path.join(modsDir, m.name, kind, f.name), fin(s.turn) ? s.turn : 0);
          const k = s.width > 0 ? s.width / z.w : s.height > 0 ? s.height / z.h : 1, big = Math.max(z.w, z.d, z.h) * k;
          if (!(big >= 0.05 && big <= 200) || Math.min(z.w, z.d) * k < 0.01) continue;
          out.push({ model, name: String(s.name || key.replace(/[_-]/g, ' ')).slice(0, 40), mod: String(about.name || m.name).slice(0, 60), object: kind === 'objects', solid: s.solid !== false, width: z.w * k, depth: z.d * k, height: z.h * k });
        } catch { /* one the game can't use either: its Mods page says why */ }
      }
    }
  }
  return out;
}

// One tree model of the player's (trees/<name>.glb): { model, width, depth, height, cut: whether any of it
// is see-through round its leaves }, or null where there's nothing the game can use
export function treeModel(modsDir, mod, name) {
  const file = path.join(modsDir, mod, 'trees', `${name}.glb`);
  try {
    const z = glbSize(file), g = glbJson(file);
    if (!(z.h >= 0.5 && z.h <= 100) || Math.min(z.w, z.d) < 0.01) return null;
    return { model: `mod:${mod}/trees/${name}`, width: z.w, depth: z.d, height: z.h, cut: (g.materials || []).some((m) => /MASK|BLEND/.test(m.alphaMode || '')) };
  } catch { return null; }
}

// What a course has put up, as its structures.json has it; null where the course isn't in the game
export function openStructures(gameDir, id) {
  const dir = gameDir && path.join(gameDir, id);
  if (!dir || !fs.existsSync(path.join(dir, 'play.json'))) return null;
  const file = path.join(dir, 'structures.json');
  let j = { version: 1, buildings: [], lines: [] };
  // (one that's there and can't be read is left alone: a mistake here would lose the player's own)
  if (fs.existsSync(file)) j = readJson(file);
  if (!j || typeof j !== 'object' || Array.isArray(j)) throw new Error('structures.json isn\'t what it should be');
  if (!Array.isArray(j.buildings)) j.buildings = [];
  if (!Array.isArray(j.lines)) j.lines = [];
  return {
    j, changed: false,
    save() {
      if (!this.changed) return;
      if (Array.isArray(j.gone) && !j.gone.length) delete j.gone;
      fs.writeFileSync(`${file}.part`, JSON.stringify(j, null, '\t'));
      fs.renameSync(`${file}.part`, file);
      this.changed = false;
    },
  };
}
// A model as the game keeps one put up. facing: which way its front looks, degrees clockwise from north
export function placedModel(m, { id, x, z, facing = 0, size = 1 }) {
  const r = (v, k = 100) => Math.round(v * k) / k, w = clamp(m.width * size, 0.02, 400);
  return {
    id, type: m.model, x: r(x), z: r(z), yaw: r(((facing % 360) + 360) % 360), width: r(w), depth: r(clamp(m.depth * size, 0.02, 400)), seed: 1,
    tall: r(m.height / m.width, 10000), solid: m.solid, object: m.object,
  };
}
