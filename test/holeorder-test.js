// The holes of a course put in order by its scorecard (lib/holeorder.js), on a made-up nine: the marks given in
// any order, and every green comes out as the hole it is.
import assert from 'node:assert/strict';
import { orderHoles, shareTees, yards, holeLine } from '../lib/holeorder.js';

const ring = ([x, y], a, b = a) => Array.from({ length: 16 }, (_, i) => [x + a * Math.cos((i / 8) * Math.PI), y + b * Math.sin((i / 8) * Math.PI)]);
const strip = (a, b, w) => { const d = Math.hypot(b[0] - a[0], b[1] - a[1]), n = [-(b[1] - a[1]) / d * w, (b[0] - a[0]) / d * w]; return [[a[0] + n[0], a[1] + n[1]], [b[0] + n[0], b[1] + n[1]], [b[0] - n[0], b[1] - n[1]], [a[0] - n[0], a[1] - n[1]]]; };
// (tee and green of each, out and back beside one another from the clubhouse at 0, 0)
const H = [[[30, 0], [380, 20]], [[400, 60], [255, 75]], [[230, 110], [690, 130]], [[700, 180], [390, 190]], [[360, 230], [200, 260]], [[170, 300], [560, 330]], [[590, 300], [1010, 260]], [[1000, 210], [830, 60]], [[800, 20], [440, -60]]];
const len = H.map(([a, b]) => Math.hypot(b[0] - a[0], b[1] - a[1]) * 1.09361);
const par = len.map((l) => (l < 230 ? 3 : l > 470 ? 5 : 4));
const card = len.map((l, i) => ({ par: par[i], yards: [Math.round(l + 4), Math.round(l - 25)] }));
const mix = (a) => a.map((v, i) => [Math.sin((i + 1) * 77.7), v]).sort((p, q) => p[0] - q[0]).map((p) => p[1]);
const greens = mix(H.map(([, g], i) => ({ id: `g${i + 1}`, pts: ring(g, 13, 10) })));
const tees = mix(H.map(([t], i) => ({ id: `t${i + 1}`, pts: ring(t, 4) })));
const fairways = mix(H.flatMap(([a, b], i) => { if (par[i] === 3) return []; const at = (t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t]; return [{ id: `f${i + 1}`, pts: strip(at(0.35), at(0.93), 15) }]; }));

const r = orderHoles({ greens, tees, fairways, card, club: [0, 0] });
assert.equal(r.error, undefined);
assert.deepEqual(r.holes.map((h) => h.green), H.map((_, i) => `g${i + 1}`), 'every green is the hole it is');
assert.deepEqual(r.holes.map((h) => h.tee), H.map((_, i) => `t${i + 1}`), 'and every tee');
for (const h of r.holes) assert.deepEqual(h.fairways, par[h.number - 1] === 3 ? [] : [`f${h.number}`], `hole ${h.number}'s fairway`);
for (const h of r.holes) assert.ok(Math.abs(h.yards - len[h.number - 1]) < 25, `hole ${h.number} is as long as it is (${h.yards}, ${Math.round(len[h.number - 1])})`);

// A practice green left over, and a hole settled by hand stays as it was said
const more = orderHoles({ greens: [...greens, { id: 'gx', pts: ring([-60, 40], 9) }], tees, fairways, card, club: [0, 0] });
assert.deepEqual(more.spare, ['gx']);
assert.equal(orderHoles({ greens, tees, fairways, card, club: [0, 0], fixed: { 5: { green: 'g2' } } }).holes[4].green, 'g2');

// A tee box further up belongs to the hole it's in line with
const up = [...tees, { id: 't1b', pts: ring([55, 1], 4) }];
assert.equal(shareTees(r.holes, up, card).t1b, 1);

// Fewer greens than the card has holes: said, not guessed
assert.ok(orderHoles({ greens: greens.slice(0, 4), tees, fairways, card }).error);
assert.ok(Math.abs(yards(holeLine(ring([0, 0], 4), [], ring([100, 0], 10))) - 109) < 8);
console.log('holeorder: ok');
