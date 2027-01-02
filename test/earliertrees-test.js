// No new trees round shapes the player changed (public/js/earliertrees.js), and the ones there stay
import assert from 'node:assert/strict';
import { beforeChanges, keepTrees, hadTree } from '../public/js/earliertrees.js';

const box = (x, z, s = 10) => [[x, z], [x + s, z], [x + s, z + s], [x, z + s]];
const data = { CourseName: 'T', Hazards: [{ coords: box(5, 0).map(([x, z]) => ({ x, y: 2, z })), orig: box(0, 0) }, { coords: box(50, 0).map(([x, z]) => ({ x, y: 2, z })) }] };

// ---- the outlines as they were
assert.equal(beforeChanges(data, null), null);
assert.equal(beforeChanges(data, { features: { tee: [{ pts: box(0, 0) }, { pts: box(9, 9), orig: box(9, 9) }, { pts: box(3, 3), src: 'photo', conf: 1 }] } }), null, 'nothing changed');
const real = { grid: 'g', features: { tee: [{ pts: box(12, 0), orig: box(0, 0) }, { pts: box(40, 0) }], water: [{ pts: box(80, 0), src: 'user', flow: true }], fairway: [{ pts: box(90, 0), orig: box(95, 0), src: 'user' }] } };
const copy = structuredClone(real), was = beforeChanges(data, real);
assert.deepEqual(was.real.features.tee.map((f) => f.pts), [box(0, 0), box(40, 0)]);
assert.deepEqual(was.real.features.water, [], 'one drawn was not there');
assert.deepEqual(was.real.features.fairway[0].pts, box(95, 0), 'one traced and then changed was');
assert.deepEqual(was.data.Hazards[0].coords[0], { x: 0, y: 2, z: 0 });
assert.equal(was.data.Hazards[1], data.Hazards[1]);
assert.equal(was.real.grid, 'g');
assert.deepEqual(real, copy, 'the course itself as it was');

// ---- the trees
const t = (x, z, h = 10, r = 2) => ({ x, z, h, r }), at = (l) => l.map((o) => `${o.x},${o.z}`).sort(), any = () => true;
const a = t(0.5, 0.5), b = t(20.5, 0.5), fresh = t(40.5, 0.5);
// one come up where a shape was moved off: left out, whether the trees it had are known or not
for (const w of [null, [[0.5, 0.5], [20.5, 0.5]]]) {
  const k = keepTrees({ now: [a, b, fresh], before: [a, b], was: w, allowed: any });
  assert.deepEqual([at(k.trees), at(k.dropped)], [at([a, b]), at([fresh])]);
}
// one it has already (put in the game before this, or lined up with the photo since) stays
assert.deepEqual(at(keepTrees({ now: [a, fresh], before: [a], was: [[0.5, 0.5], [40.5, 0.5]], allowed: any }).trees), at([a, fresh]));
// one that stood off a path by up to 3 m is that tree, not a new one; one further is new
assert.deepEqual(at(keepTrees({ now: [a, fresh], before: [a], was: [[0.5, 0.5], [42.5, 1.5]], allowed: any }).trees), at([a, fresh]));
assert.deepEqual(at(keepTrees({ now: [a, fresh], before: [a], was: [[0.5, 0.5], [44.5, 0.5]], allowed: any }).trees), at([a]));
// (a neighbour that is found itself doesn't count as one moved)
assert.equal(hadTree([[22.5, 0.5]], [b, t(22.5, 0.5)])(b), false);
// a new one in the place of one it had: the one it had is back, where one may stand
const tall = t(0.5, 0.5, 12), small = t(3.5, 0.5, 8);
assert.deepEqual(at(keepTrees({ now: [small], before: [tall], was: [[0.5, 0.5]], allowed: any }).trees), at([tall]));
assert.deepEqual(at(keepTrees({ now: [small], before: [tall], was: [[0.5, 0.5]], allowed: () => false }).trees), [], 'not under the shape as it is now');
assert.deepEqual(at(keepTrees({ now: [], before: [tall], was: [], allowed: any }).trees), [], 'nor one it never had');
// (a sharer's list leaves out the photo's trees: one of those is put back without being in it)
for (const shared of [false, true]) assert.equal(keepTrees({ now: [], before: [{ ...tall, photo: true }], was: [], shared, allowed: any }).trees.length, shared ? 1 : 0);
// those the player planted stay, and aren't planted twice
assert.deepEqual(at(keepTrees({ now: [{ ...fresh, user: true }], before: [{ ...a, user: true }], was: [[0.5, 0.5]], allowed: any }).trees), at([fresh]));
console.log('earlier trees: ok');
