// Plants and pine straw put down by hand in the course editor: what's kept of them (lib/groundcover.js), and
// what the earlier versions' list says of them (lib/historydiff.js)
//   node test/groundcover-test.js
import assert from 'node:assert/strict';
import { cleanBeds, cleanStrokes, MAX_PLANTS } from '../lib/groundcover.js';
import { compareStates } from '../lib/historydiff.js';
import { badShared } from '../lib/coursecheck.js';

// the assistant's groups come back to the letter (it finds its own again by that: lib/coursemcp.js takeOne)...
const theirs = { plant: 'blossom', colors: ['#f2a3bf', '#ffffff'], pts: [[1.25, -3.1, 1.1, 1], [2, 4, 0.95, 0]] };
// ...through the game, whose sizes are floats
const back = { ...theirs, pts: theirs.pts.map(([x, z, s, c]) => [x, z, Math.fround(s), c]) };
assert.equal(JSON.stringify(cleanBeds([back])), JSON.stringify([theirs]));
const mine = { plant: 'flowers', colors: ['#AA00FF'], pts: [[0, 0, 9, 7], [NaN, 0, 1, 0], [1, 1, -1, 0], 'x'], mine: true };
assert.deepEqual(cleanBeds([mine, null, { plant: 'cactus', colors: ['#ffffff'], pts: [[0, 0, 1, 0]] }, { ...theirs, colors: ['red'] }, { ...theirs, pts: [] }]),
  [{ plant: 'flowers', colors: ['#aa00ff'], pts: [[0, 0, 3, 0]], mine: true }]);
const lots = { ...theirs, pts: Array.from({ length: MAX_PLANTS - 5 }, (_, i) => [i, 0, 1, 0]) };
assert.equal(cleanBeds([lots, lots]).reduce((n, b) => n + b.pts.length, 0), MAX_PLANTS);

assert.deepEqual(cleanStrokes([{ pts: [[1.005, 2], [3, 4]], r: 4, clear: false }, { pts: [[0, 0]], r: 2, clear: true }, { pts: [], r: 2 }, { pts: [[0, 0]], r: 60 }, { pts: [[0, null]], r: 1 }], 10),
  [{ pts: [[1, 2], [3, 4]], r: 4 }, { pts: [[0, 0]], r: 2, clear: true }]);

const state = (real) => ({ course: { Holes: [] }, real, game: null });
const did = JSON.stringify(compareStates(state({}), state({ pineStraw: [{ pts: [[0, 0], [10, 0]], r: 4 }], beds: [theirs] })));
assert.match(did, /Pine straw painted/);
assert.match(did, /Planting/);
assert.doesNotMatch(did, /all grass/);
const shared = (real) => badShared({ course: { Holes: [], GolfSimBuilder: { osmType: 'way', osmId: 7 } }, real });
assert.equal(shared({ pineStraw: [{ pts: [[0, 0]], r: 4 }], beds: cleanBeds([mine]) }), null);
assert.match(shared({ pineStraw: 'x' }), /pineStraw/);
assert.match(shared({ pineStraw: [{ pts: [['a', 0]] }] }), /pineStraw/);
console.log('groundcover ok');
