// Shapes that came from an aerial photo: left out of a shared course, and found again where it's built (lib/photoshapes.js)
//   node test/photoshapes-test.js
import assert from 'node:assert/strict';
import { findAgain, fromPhoto, leaveOut } from '../lib/photoshapes.js';
import { readShared } from '../lib/coursecheck.js';

const ring = (x, z, r = 10, n = 16) => Array.from({ length: n }, (_, i) => { const a = (i / n) * 2 * Math.PI; return [Math.round((x + r * Math.cos(a)) * 100) / 100, Math.round((z + r * Math.sin(a)) * 100) / 100]; });
const stream = (z, w) => { const xs = Array.from({ length: 20 }, (_, i) => i * 10); return [...xs.map((x) => [x, z + w]), ...xs.reverse().map((x) => [x, z - w])]; };
const penalty = (pts) => ({ coords: pts.map(([x, z]) => ({ x, y: 0, z })) });
const hole = (n, x, z) => ({ HoleNumber: n, Tees: [{ TeeType: 'GreenCenterPoint', Position: { x, y: 1, z } }], Pins: ['Thursday', 'Sunday'].map((Day, i) => ({ Day, Position: { x: x + i * 8, y: 1, z } })) });

for (const [kind, s, is] of [
  ['green', {}, false], ['green', { src: 'gen', conf: 0 }, false], ['green', { src: 'photo', conf: 0.8 }, true], ['green', { src: 'user' }, false],
  ['green', { src: 'user', conf: 0.7, forHole: 3 }, true], ['green', { src: 'user', conf: 0, forHole: 3 }, false], ['tee', { src: 'user', photo: true }, true],
  ['bunker', { fit: 2, osm: [] }, false], ['water', { flow: true }, false], ['water', { flow: true, banks: true }, true], ['water', { sea: true }, true],
  ['water', { flow: true, banks: true, pts: [[0, 5], [9, 5], [9, 8]], orig: [[0, 0], [9, 0], [9, 3]] }, false], ['water', { flow: true, banks: true, pts: [[0, 0], [9, 0], [9, 3]], orig: [[0, 0], [9, 0], [9, 3]] }, true],
  ['water', { flow: true, banks: true, aligned: true, pts: [[0, 5], [9, 5], [9, 8]], orig: [[0, 0], [9, 0], [9, 3]] }, true], ['water', { flow: true, banks: true, src: 'user' }, false], ['water', { flow: true, banks: true, src: 'user', photo: true }, true], ['parking', { auto: true }, true], ['parking', {}, false],
]) assert.equal(fromPhoto(kind, s), is, `${kind} ${JSON.stringify(s)}`);

// ---- the sharer's course
const sea = ring(600, 0, 150, 60), pond = ring(-300, 0, 30), green = ring(0, 0, 14);
const theirs = {
  course: { CourseName: 'Test', Holes: [hole(1, 0, 0), hole(2, 300, 300)], Hazards: [penalty(sea), penalty(pond), penalty(stream(-200, 2))] },
  real: { features: {
    green: [{ pts: green, src: 'photo', conf: 0.9, forHole: 1 }, { pts: ring(300, 300), hole: false }],
    fairway: [{ pts: ring(100, 0, 60), hole: false }, { pts: green, hole: true }, { pts: ring(100, 20, 5), hole: true }],
    bunker: [{ pts: ring(30, 0, 4), src: 'user', photo: true }, { pts: ring(500, 500, 4), src: 'user', photo: true }, { pts: ring(40, 40, 4), fit: 2, osm: ring(41, 40, 4) }],
    water: [{ pts: sea, sea: true }, { pts: ring(600, 0, 20), sea: true, hole: true }, { pts: pond, hole: false }, { pts: stream(-200, 6), flow: true, banks: true }],
    parking: [{ pts: ring(-100, -100), auto: true }, { pts: ring(-150, -100) }],
  }, userTrees: [{ x: 1, z: 2 }] },
};
const before = structuredClone(theirs), sent = structuredClone(theirs);
assert.equal(leaveOut(sent), 6);
const f = sent.real.features;
assert.deepEqual(Object.fromEntries(Object.entries(f).map(([k, l]) => [k, l.length])), { green: 1, fairway: 2, bunker: 1, water: 1, parking: 1 }, 'what is left');
assert.ok(!f.fairway.some((s) => s.hole && s.pts.length === green.length && s.pts[0][0] === green[0][0]), 'the cut-out round the green too');
assert.equal(sent.course.Hazards.length, 2, "the sea's penalty area too; the pond's, and the map's own line of the stream, stay");
assert.deepEqual(f.bunker[0], before.real.features.bunker[2], 'a bunker slid into place keeps the outline the map gave it');
// (nothing of an outline goes: a note is a kind and one point)
for (const n of sent.real.leftOut) { assert.equal(n.at.length, 2); assert.ok(Object.keys(n).every((k) => ['kind', 'at', 'sea', 'flow', 'penalty'].includes(k))); }
assert.deepEqual(sent.real.leftOut.filter((n) => n.penalty).map((n) => n.sea), [true]);
assert.deepEqual(sent.real.leftOut.find((n) => n.flow).at.map((v, i) => Math.abs(v - [95, -200][i]) < 12), [true, true]);
const again = structuredClone(sent);
assert.equal(leaveOut(again), 0, 'nothing more to leave out');
assert.deepEqual(again, sent);

// ---- found again on another PC, a little differently
const built = {
  course: { Holes: [hole(1, 3, 1), hole(2, 300, 300)], Hazards: [penalty(ring(603, 0, 150, 60)), penalty(pond), penalty(stream(-200, 2)), penalty(stream(-400, 2))] },
  real: { features: {
    green: [{ pts: ring(3, 1, 4.5), src: 'photo', conf: 0.8, forHole: 1 }, { pts: ring(300, 300) }],
    bunker: [{ pts: ring(31, 0, 4), src: 'photo', conf: 0.6 }, { pts: ring(200, 0, 4), src: 'photo', conf: 0.6 }],
    water: [{ pts: ring(603, 0, 150, 60), sea: true }, { pts: ring(603, 0, 20), sea: true, hole: true }, { pts: pond }, { pts: stream(-200, 2), flow: true }, { pts: stream(-400, 2), flow: true }],
  } },
};
const laid = structuredClone(sent), notes = laid.real.leftOut;
delete laid.real.leftOut;
assert.deepEqual(findAgain(built, laid, notes), { found: 4, lost: 2 });   // (a bunker nobody else would find, and a car park)
const l = laid.real.features;
assert.equal(l.green.length, 2);
assert.equal(l.bunker.length, 2, 'only what a note is about: not another bunker the photo has');
assert.equal(l.water.length, 4, 'the sea with its island, the pond, and one stream of the two');
assert.equal(laid.course.Hazards.length, 3, "the sea's penalty area back, and the stream's not twice");
// (the Thursday pin was on the new green and stays; the Sunday one, 8 m out, wasn't)
assert.deepEqual(laid.course.Holes[0].Pins.map((p) => p.Position.x), [0, 8], 'a pin with no better place stays');
const built2 = structuredClone(built);
built2.course.Holes[0].Pins[1].Position = { x: 5, y: 2, z: 1 };
const laid2 = structuredClone(sent);
findAgain(built2, laid2, notes);
assert.deepEqual(laid2.course.Holes[0].Pins.map((p) => p.Position.x), [0, 5], 'one off the green goes where this PC would put it');

// a shape of the sharer's own is never covered
const drawn = structuredClone(sent);
drawn.real.features.green.push({ pts: ring(2, 0, 15), src: 'user' });
findAgain(built, drawn, [{ kind: 'green', at: [0, 0] }]);
assert.equal(drawn.real.features.green.length, 2);

// notes someone made up
for (const bad of [null, 5, [null], [{}], [{ kind: 'green' }], [{ kind: '__proto__', at: [0, 0] }], [{ kind: 'constructor', at: [0, 0] }], [{ kind: 'green', at: ['a', 0] }], [{ kind: 'green', at: [1e9, 1e9] }]])
  assert.equal(findAgain(built, structuredClone(sent), bad).found, 0);
const file = { course: { CourseName: 'T', CourseLat: 40, CourseLong: -84, Holes: [{ HoleNumber: 1, Tees: [], Pins: [] }], GolfSimBuilder: { osmType: 'way', osmId: 5 } }, real: { features: {}, leftOut: notes } };
let why = null; try { readShared(JSON.stringify(file)); } catch (e) { why = e.message; }
let without = null; try { readShared(JSON.stringify({ ...file, real: { features: {} } })); } catch (e) { without = e.message; }
assert.equal(why, without, 'the check takes notes');
assert.throws(() => readShared(JSON.stringify({ ...file, real: { features: {}, leftOut: 'x' } })));
// ---- a creek moved by hand goes as it is, and the map's own of it isn't put back, not even for its neighbour's note
{
  const at = (x) => stream(-200, 3).map(([a, z]) => [a + x, z]);
  const file = { course: {}, real: { features: { water: [{ pts: at(0), flow: true, banks: true }, { pts: at(190).map(([x, z]) => [x, z + 15]), orig: at(190), flow: true, banks: true }] } } };
  const went = structuredClone(file.real.features.water[1].pts);
  assert.equal(leaveOut(file), 1);
  const here = { course: {}, real: { features: { water: [{ pts: at(190), flow: true }, { pts: at(0), flow: true }] } } }, got = structuredClone(file);
  assert.deepEqual(findAgain(here, got, [...file.real.leftOut, { kind: 'water', at: [285, -200], flow: true }]), { found: 1, lost: 1 });
  assert.deepEqual(got.real.features.water.map((s) => s.pts), [went, at(0)]);
}

console.log('photo shapes: ok');
