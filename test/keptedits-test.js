// What the player changed by hand stays when a course is built again: its water (lib/keptwater.js) and its trees, where
// another aerial photo has them standing a little elsewhere (lib/coursetrees.js followTrees)
//   node test/keptedits-test.js
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { handWater, layWater } from '../lib/keptwater.js';
import { followTrees } from '../lib/coursetrees.js';
import { riverRibbon, savedShapes } from '../lib/builder.js';

const box = (x, z, w = 20) => [[x, z], [x + w, z], [x + w, z + w], [x, z + w]];
const shift = (pts, x, z) => pts.map(([a, b]) => [a + x, b + z]);

// ---- ponds: one moved, one drawn, one left alone, and the sea
const island = { hole: true, pts: box(14, 8, 3) };
const old = [{ pts: box(8, 0), orig: box(0, 0) }, island, { pts: box(200, 0), src: 'user' }, { pts: box(100, 0) }, { pts: box(900, 0, 300), sea: true }];
const keep = handWater(old);
assert.deepEqual(keep, [old[0], old[2], island]);
const mapped = [{ pts: box(0, 0) }, { hole: true, pts: box(6, 8, 3) }, { pts: box(101, 0) }, { pts: box(400, 0) }];
assert.deepEqual(layWater(mapped, keep), { list: [mapped[2], mapped[3], ...keep], kept: 2 });
assert.equal(layWater(mapped, handWater([{ pts: box(100, 0) }])), null, 'nothing changed by hand: the map as it is');

// ---- a creek in pieces, one of them moved: all of it stays, the map's goes, another creek doesn't
const creek = riverRibbon([[0, 0], [0, 400]], 3), other = riverRibbon([[300, 0], [300, 200]], 3);
assert.ok(creek.length > 1);
const fitted = creek.map((s) => ({ ...s, banks: true }));
fitted[1] = { ...fitted[1], orig: fitted[1].pts, pts: shift(fitted[1].pts, 12, 0) };
const r = layWater([...creek, ...other], handWater(fitted));
assert.deepEqual(r.list, [...other, ...fitted]);
// (and written down so, or the next update would take the map's again)
const plain = JSON.parse(JSON.stringify(savedShapes({ water: r.list }))).water;
assert.deepEqual(handWater(plain), plain);
assert.ok(plain.slice(other.length).every((s) => s.banks) && plain[other.length + 1].orig);

// ---- trees
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'keptedits-')), file = path.join(dir, 'trees_design.json');
try {
  const run = (trees, was, now, never) => {
    fs.writeFileSync(file, JSON.stringify({ version: 1, size: 1, trees }));
    const n = followTrees(dir, was, now, never);
    return [n, JSON.parse(fs.readFileSync(file, 'utf8')).trees];
  };
  const gone = (x, z, more) => ({ x, z, removed: true, ...more });
  assert.deepEqual(run([gone(10, 10)], [[10, 10]], [[12, 11], [13.5, 10]]), [1, [gone(12, 11)]], 'to the nearest');
  assert.deepEqual(run([gone(10, 10, { found: true })], [], [[11, 10]]), [1, [gone(11, 10)]], 'a shared one');
  assert.deepEqual(run([gone(10, 10)], [], [[11, 10]]), [0, [gone(10, 10)]], 'one grown round another: left');
  assert.deepEqual(run([gone(10, 10)], [[10, 10]], [[14, 10]]), [0, [gone(10, 10, { found: true })]], 'none near: kept for another time');
  assert.deepEqual(run([gone(10, 10, { found: true })], [], [[10.01, 10]]), [0, [gone(10, 10)]], 'where it was');
  assert.deepEqual(run([gone(10, 10), { x: 12, z: 10, kind: 'pine' }], [[10, 10]], [[12, 10]])[1][0], gone(10, 10, { found: true }), 'not one another edit has');
  assert.deepEqual(run([gone(10, 10)], [[10, 10]], [[11, 10]], [[11, 10]])[0], 0, "not one the player placed");
  const plus = { x: 10, z: 10, added: true, kind: 'oak' };
  assert.deepEqual(run([plus], [[10, 10]], [[11, 10]]), [0, [plus]], 'an added one stays put');
  assert.deepEqual(run([gone(10, 10), gone(13, 10)], [[10, 10], [13, 10]], [[12, 10], [15, 10]])[1], [gone(10, 10, { found: true }), gone(12, 10)], 'two never to one tree');
} finally { fs.rmSync(dir, { recursive: true, force: true }); }
console.log('kept edits: ok');
