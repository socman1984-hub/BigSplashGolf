// A layout marked on a photo (lib/courselayout.js) and outlines moved onto the edge (lib/photoedge.js)
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { readPhoto, snapOutline } from '../lib/photoedge.js';
import { checkLayout, layoutLines, layoutShapes, readLayout, saveLayout } from '../lib/courselayout.js';

// ---- a striped fairway (an ellipse), rough round it, a path close beside it
const w = 400, h = 300, rgb = Buffer.alloc(w * h * 3);
const inside = (x, y) => ((x - 200) / 130) ** 2 + ((y - 150) / 50) ** 2 < 1;
for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
  let c = [62, 84, 50];
  if (inside(x, y)) c = Math.floor(x / 12) % 2 ? [92, 118, 62] : [84, 109, 58];
  if (y >= 214 && y < 222) c = [172, 160, 150];
  rgb.set(c, (y * w + x) * 3);
}
const photo = readPhoto({ w, h, rgb });
const ring = (a, b, n = 20, dx = 0, dy = 0) => Array.from({ length: n }, (_, i) => [200 + dx + a * Math.cos((i / n) * 2 * Math.PI), 150 + dy + b * Math.sin((i / n) * 2 * Math.PI)]);
const offs = (pts) => pts.map(([x, y]) => { const r = Math.hypot((x - 200) / 130, (y - 150) / 50); return Math.abs(r - 1) * Math.hypot(x - 200, y - 150) / r; });
// (5 px is 2 m: as far out as the tight ends may be; everywhere else far nearer)
const miss = (pts) => Math.max(...offs(pts)), usual = (pts) => offs(pts).reduce((a, b) => a + b, 0) / pts.length;
for (const [name, drawn] of [['inside it', ring(122, 42)], ['outside it', ring(138, 58)], ['to one side', ring(130, 50, 20, 6, -6)], ['the other way round', ring(122, 42).reverse()]]) {
  const r = snapOutline(photo, drawn, { px: 0.4 });
  console.log(`drawn ${name}: usually ${usual(r.pts).toFixed(1)} px off, at most ${miss(r.pts).toFixed(1)}; sure ${r.sure}`);
  assert.ok(miss(r.pts) < 5 && usual(r.pts) < 2, `drawn ${name}: on the edge`);
  assert.ok(r.sure > 0.9, `drawn ${name}: the edge shows (${r.sure})`);
}
// (nothing to see: it stays about where it was drawn, and says so)
const plain = readPhoto({ w, h, rgb: Buffer.alloc(w * h * 3, 90) });
const r0 = snapOutline(plain, ring(130, 50), { px: 0.4 });
assert.ok(miss(r0.pts) < 4 && r0.sure === 0 && r0.hidden.length === r0.pts.length, 'no edge: left as drawn, none of it sure');
// (sand, as grey as a path, is found with sand: true)
const sandy = Buffer.alloc(w * h * 3);
for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) sandy.set(inside(x, y) ? [214, 200, 178] : [62, 84, 50], (y * w + x) * 3);
assert.ok(miss(snapOutline(readPhoto({ w, h, rgb: sandy }), ring(126, 46), { px: 0.4, reach: 3, sand: true }).pts) < 4, 'a bunker');

// ---- layouts
const good = {
  scorecard: 'https://example.com/card', holes: [
    { number: 2, par: 3, index: 18, card: 150, line: [[39.001, -84], [39.002, -84]] },
    { number: 1, par: 4, index: 1, card: 380, line: [[39, -84], ['x', 1], [39.001, -84.001], [39.003, -84]], doubt: 'why' },
  ],
  shapes: { green: [{ hole: 1, sure: 0.9, pts: [[39.003, -84], [39.0031, -84], [39.003, -84.0001]] }, { hole: 7, sure: 9, pts: [[1, 1], [2, 2], [3, 3]] }, { pts: [[1, 1]] }], lake: [1] },
};
const l = checkLayout(good);
assert.deepEqual(l.holes.map((x) => x.number), [1, 2]);
assert.equal(l.holes[0].line.length, 3, 'a bad point is left out');
assert.equal(l.shapes.green.length, 2, 'an outline of one point is left out');
assert.deepEqual([l.shapes.green[1].hole, l.shapes.green[1].sure], [null, 1], 'a hole it has not got, and sureness over 1');
assert.ok(!('lake' in l.shapes));
assert.throws(() => checkLayout({ holes: [] }), /no holes/);
assert.throws(() => checkLayout({ holes: [good.holes[0], good.holes[0]] }), /hole 2 twice/);
assert.throws(() => checkLayout({ holes: [{ number: 1, line: [[39, -84]] }] }), /no line/);
const frame = { toEN: (lat, lon) => [(lon + 84) * 1e5, (lat - 39) * 1e5] };
const lines = layoutLines(l, frame);
assert.deepEqual([lines[0].ref, lines[0].par, lines[0].handicap, lines[0].pts.length], ['1', 4, 1, 3]);
const shapes = layoutShapes(l, frame);
assert.deepEqual([shapes.green[0].src, shapes.green[0].conf, shapes.green[0].forHole], ['photo', 0.9, 1]);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'layout-'));
assert.equal(readLayout(dir), null);
saveLayout(dir, l);
assert.deepEqual(readLayout(dir), l, 'kept beside the course as it was');
fs.rmSync(dir, { recursive: true });
console.log('course layout: all passed');
