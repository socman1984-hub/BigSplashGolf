// The trees a course has in the game, for the player's AI assistant (lib/coursemcp.js: set_trees): what
// kind each is and how tall, and some of them made another kind, another height or drawn as one of the
// player's own tree models, where they stand.
//
// The game's lists (trees.json, drawn, and play.json's trees, what the ball hits) are the same trees in the
// same order and are only read here: the game drops every edit when they disagree. What's changed goes in
// trees_design.json, tree by tree, as the game's own tree designer keeps it (OTGTreeDesign.h FOTGTreeEdit).

import fs from 'node:fs';
import path from 'node:path';

const r2 = (v) => Math.round(v * 100) / 100, clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const readJson = (f) => JSON.parse(fs.readFileSync(f, 'utf8').replace(/^\uFEFF/, ''));
const SIZE = [0.4, 2.5], HEIGHT = [2, 40], NEAR = 0.15;      // (FOTGTreeEdit's)
export const MOST_TREES = 3000;                              // one change may touch
export const isTreeModel = (m) => /^mod:[^/]+\/trees\/[^/]+$/.test(m || '');

// null where the course isn't in the game
export function openTrees(gameDir, id) {
  const dir = gameDir && path.join(gameDir, id);
  if (!dir || !fs.existsSync(path.join(dir, 'play.json'))) return null;
  const file = path.join(dir, 'trees_design.json');
  let j = { version: 1, size: 1, density: 1 };
  // (one that's there and can't be read is left alone: a mistake here would lose the player's own)
  if (fs.existsSync(file)) j = readJson(file);
  if (!j || typeof j !== 'object' || Array.isArray(j)) throw new Error('trees_design.json isn\'t what it should be');
  if (!Array.isArray(j.trees)) j.trees = [];
  let play = readJson(path.join(dir, 'play.json')).trees || [], drawn = [];
  try { drawn = readJson(path.join(dir, 'trees.json')); } catch { /* none */ }
  const paired = Array.isArray(drawn) && drawn.length === play.length;
  if (!paired) play = [];
  const key = (x, z) => `${Math.round(x)},${Math.round(z)}`;
  return {
    j, paired, changed: false,
    editAt(x, z) { return j.trees.find((e) => Math.abs(e.x - x) < NEAR && Math.abs(e.z - z) < NEAR); },
    // Every tree as it stands now: [{ x, z, h, kind, model, edit }]
    list() {
      const near = new Map();
      for (const e of j.trees) { const k = key(e.x, e.z); if (!near.has(k)) near.set(k, []); near.get(k).push(e); }
      const at = (x, z) => {
        for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) for (const e of near.get(key(Math.round(x) + a, Math.round(z) + b)) || []) if (Math.abs(e.x - x) < NEAR && Math.abs(e.z - z) < NEAR) return e;
        return null;
      };
      const look = (kind) => j.species?.[kind] || {}, out = [];
      const add = (x, z, h, kind, edit) => {
        const k = edit?.kind || kind, own = edit?.model && edit.model !== 'auto' ? edit.model : look(k).model;
        out.push({ x, z, h: h * (edit?.size ?? 1) * (look(k).size ?? 1) * (j.size ?? 1), kind: k, model: own && own !== 'auto' ? own : '', edit });
      };
      play.forEach((t, i) => { const e = at(t[0], t[1]); if (!e?.removed) add(t[0], t[1], drawn[i].h / 100, t[4], e); });
      for (const e of j.trees) if (e.added && !e.removed) add(e.x, e.z, e.height || 12, e.kind, e);
      return out;
    },
    // (the models any tree is drawn with)
    models() { return [...new Set([...j.trees.filter((e) => !e.removed).map((e) => e.model), ...Object.values(j.species || {}).map((s) => s?.model)])].filter(isTreeModel); },
    save() {
      if (!this.changed) return;
      fs.writeFileSync(`${file}.part`, JSON.stringify(j, null, '\t'));
      fs.renameSync(`${file}.part`, file);
      this.changed = false;
    },
  };
}

// The course got ready for the game again: where its trees were found in another aerial photo, or a newer one, they
// stand a little elsewhere, and an edit is found by where its tree stands (to 15 cm). So each edit of a tree that stood
// there before (was: play.json's trees then) goes to the nearest one within FOLLOW now that no other edit has. One in a
// shared course says it had its tree where it was made (found: OTGCourseFile.cpp MarkFoundTrees); any other, of a tree
// grown round another or planted in a forest, stands by itself and is left. never: [[x, z]], trees the player placed
// Returns how many went
const FOLLOW = 3;
export function followTrees(dir, was, now, never = []) {
  const file = path.join(dir, 'trees_design.json');
  if (!now.length || !fs.existsSync(file)) return 0;
  const j = readJson(file);
  if (!Array.isArray(j?.trees)) return 0;
  const grid = (list) => { const m = new Map(); list.forEach(([x, z], i) => { const k = `${Math.floor(x / 4)},${Math.floor(z / 4)}`; if (!m.has(k)) m.set(k, []); m.get(k).push([x, z, i]); }); return m; };
  const around = (m, x, z) => { const out = []; for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) out.push(...(m.get(`${Math.floor(x / 4) + a},${Math.floor(z / 4) + b}`) || [])); return out; };
  const at = (m, x, z) => around(m, x, z).find((t) => Math.abs(t[0] - x) < NEAR && Math.abs(t[1] - z) < NEAR);
  const before = grid(was), there = grid(now), placed = grid(never), taken = new Set(), lost = [];
  let changed = false;
  for (const e of j.trees) {
    if (!e || e.added || !Number.isFinite(e.x) || !Number.isFinite(e.z)) continue;
    const t = at(there, e.x, e.z);
    if (t) { taken.add(t[2]); if (e.found) { delete e.found; changed = true; } }
    else if (e.found === true || at(before, e.x, e.z)) lost.push(e);
  }
  const pairs = lost.flatMap((e) => around(there, e.x, e.z).map(([x, z, i]) => ({ e, x, z, i, d: Math.hypot(x - e.x, z - e.z) })))
    .filter((p) => p.d <= FOLLOW && !taken.has(p.i) && !at(placed, p.x, p.z)).sort((a, b) => a.d - b.d);
  const gone = new Set();
  for (const { e, x, z, i } of pairs) {
    if (gone.has(e) || taken.has(i)) continue;
    gone.add(e); taken.add(i);
    Object.assign(e, { x, z });
    delete e.found;
  }
  // (its tree isn't there at all now: kept, in case it is again)
  for (const e of lost) if (!gone.has(e) && e.found !== true) { e.found = true; changed = true; }
  if (gone.size || changed) { fs.writeFileSync(`${file}.part`, JSON.stringify(j, null, '\t')); fs.renameSync(`${file}.part`, file); }
  return gone.size;
}

// How many of each kind, most first: "14 oak (12-24 m), 3 pine (20 m)"
export function kindsSaid(trees) {
  const by = new Map();
  for (const t of trees) { const k = t.model ? `${t.kind} drawn as ${t.model}` : t.kind; if (!by.has(k)) by.set(k, []); by.get(k).push(t.h); }
  return [...by].sort((a, b) => b[1].length - a[1].length).map(([k, hs]) => {
    const lo = Math.round(hs.reduce((a, h) => Math.min(a, h), Infinity)), hi = Math.round(hs.reduce((a, h) => Math.max(a, h), 0));
    return `${hs.length} ${k} (${lo === hi ? lo : `${lo}-${hi}`} m)`;
  }).join(', ');
}

const same = (e, f) => !!e && ['added', 'removed', 'kind', 'model', 'size', 'height'].every((k) => (e[k] ?? null) === (f[k] ?? null));

// Trees in an area (test) made another kind (species), drawn as a model ('auto': the game's own again), or
// made about as tall as height on average, each keeping what makes it taller or shorter than the rest.
// Returns { n, was } (was: what kinds they were) and fills un; wrong(text) is thrown where nothing can be done
export function setTrees(T, { test, where, from, species, model, height }, un, wrong) {
  if (!T.paired) throw wrong('The course\'s tree lists disagree, so its trees can\'t be changed one by one: put the course in the game again first');
  const all = T.list().filter((t) => test(t.x, t.z)), pick = from?.length ? all.filter((t) => from.includes(t.kind)) : all;
  if (!pick.length) throw wrong(`no ${from?.length ? from.join(' or ') : 'trees'} ${where}${all.length ? `: there are ${kindsSaid(all)}` : ''}`);
  const mean = pick.reduce((a, t) => a + t.h, 0) / pick.length, k = height ? height / mean : 1;
  const todo = pick.filter((t) => (species && t.kind !== species) || (model !== undefined && t.model !== (model === 'auto' ? '' : model)) || Math.abs(k - 1) > 0.08);
  if (!todo.length) throw wrong(`the trees ${where} are that already`);
  if (todo.length > MOST_TREES) throw wrong(`${todo.length} trees ${where}: ${MOST_TREES} at most in one change`);
  const at = [];
  let high = 0;
  for (const t of todo) {
    const was = t.edit ? { ...t.edit } : null, e = { ...(t.edit || { x: t.x, z: t.z }) };
    if (species && t.kind !== species) { e.kind = species; if (model === undefined) delete e.model; }
    if (model !== undefined) e.model = model;
    if (k !== 1) e.size = r2(clamp((t.edit?.size ?? 1) * k, ...SIZE));
    if (t.edit) T.j.trees[T.j.trees.indexOf(t.edit)] = e; else T.j.trees.push(e);
    high += t.h * (e.size ?? 1) / (t.edit?.size ?? 1);
    at.push({ was, now: { ...e } });
  }
  un.trees = at;
  T.changed = true;
  // (high: how tall they came out: one can only be made 0.4 to 2.5 times what it was)
  return { n: todo.length, high: high / todo.length, was: kindsSaid(pick.filter((t) => todo.includes(t))) };
}

// New trees, each of a kind and a height, and drawn as a model where there is one
export function addTreesAt(T, points, { species, model, height }, un) {
  un.trees = points.map(([x, z], i) => {
    // (not all to the same height, and the same every time; the first, or a lone one, as tall as asked)
    const e = { x: r2(x), z: r2(z), added: true, kind: species, ...(model && model !== 'auto' ? { model } : {}), size: 1, height: r2(clamp(height * (0.9 + 0.2 * (((i * 137.5 + 50) % 100) / 100)), ...HEIGHT)) };
    T.j.trees.push(e);
    return { was: null, now: { ...e } };
  });
  T.changed = true;
}

// Taken back: each tree as it was, unless the player has changed it since
export function takeTrees(T, at) {
  for (const { was, now } of at) {
    const e = T.editAt(now.x, now.z);
    if (!same(e, now)) continue;
    const i = T.j.trees.indexOf(e);
    if (was) T.j.trees[i] = { ...was }; else T.j.trees.splice(i, 1);
  }
  T.changed = true;
}
