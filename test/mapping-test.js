// A course with no holes on the map, mapped by an assistant from its photo (lib/mapping.js): the tools one after
// the other on a made-up photo of a three-hole course, what the game is told, holes swapped, and the layout that
// comes out. No network: the boundary and the photo are made here.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createCourseMcp } from '../lib/coursemcp.js';
import { openMap, mapState, prepareMap, swapHoles, dropMap, layoutOf, mapBuilt, latestMap, mapKey, readMap } from '../lib/mapping.js';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-map-'));
try {
  // 500 x 400 m: three holes one above another, out, back and out again
  const W = 500, D = 400, LAT = 40, LON = -83, kLat = 111132, kLon = 111320 * Math.cos(((LAT + D / 2 / kLat) * Math.PI) / 180);
  const GREENS = [[420, 80], [150, 190], [430, 320]], TEES = [[60, 80], [450, 190], [60, 320]], FAIRWAYS = [[150, 380, 80], [190, 380, 190], [150, 390, 320]];
  const inGreen = (x, y) => GREENS.some((g) => ((x - g[0]) / 15) ** 2 + ((y - g[1]) / 12) ** 2 < 1);
  const inFairway = (x, y) => FAIRWAYS.some(([a, b, c]) => x > a && x < b && Math.abs(y - c) < 15);
  const inTee = (x, y) => TEES.some((t) => Math.abs(x - t[0]) < 7 && Math.abs(y - t[1]) < 4);
  const colour = (x, y) => (inGreen(x, y) ? [150, 185, 110] : inTee(x, y) ? [125, 165, 85] : inFairway(x, y) ? [105, 145, 70] : [70, 95, 50]);
  let asked = 0;
  const fetchPhoto = async (b, w, h) => {
    asked++;
    const rgb = Buffer.alloc(w * h * 3);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const X = (b.minLon + ((x + 0.5) / w) * (b.maxLon - b.minLon) - LON) * kLon, Y = D - (b.maxLat - ((y + 0.5) / h) * (b.maxLat - b.minLat) - LAT) * kLat, c = colour(X, Y), n = ((x * 7 + y * 13) % 5) - 2;
      for (let k = 0; k < 3; k++) rgb[(y * w + x) * 3 + k] = c[k] + n;
    }
    return { w, h, rgb };
  };
  const area = { minlat: LAT, minlon: LON, maxlat: LAT + D / kLat, maxlon: LON + W / kLon };
  const load = async () => ({ picked: false, area, frame: { toLL: ([x, z]) => [LAT + z / kLat, LON + x / kLon] }, boundary: [[0, 0], [W, 0], [W, D], [0, D]], features: { water: [] } });
  const mcp = createCourseMcp({ coursesDir: dir, load, fetchPhoto });
  const call = async (name, args = {}, bad = false) => { const r = await mcp.call(name, args); assert.equal(!!r.isError, bad, `${name}: ${r.content[0].text}`); return r; };

  // Nothing opened in the game: the assistant is told how
  assert.match((await call('map_course', {}, true)).content[0].text, /Map it with Claude/);
  assert.equal(mapKey('way', '../x'), null);
  assert.equal(readMap(dir, '../x'), null);
  const { key } = openMap(dir, { osmType: 'way', osmId: 77, name: 'Made Up Links', location: 'Nowhere' });
  assert.equal(latestMap(dir), key);
  assert.equal(mapState(dir, key).state, 'open');
  // (the game and the assistant ask for the photo at once: it's downloaded once)
  await Promise.all([prepareMap(dir, key, { load, fetchPhoto }), call('map_course')]);
  const first = asked;
  const start = await call('map_course');
  assert.equal(asked, first, 'the photo is kept');
  assert.ok(start.content.some((c) => c.type === 'image'));
  assert.match(start.content[0].text, /way-77/);

  // Marked a little off: each outline comes to the edge that shows. The photo goes 60 m past the boundary
  const at = ([x, y]) => [x + 60, y + 60];
  const box = (x0, y0, x1, y1, n = 6) => { const c = [[x0, y0], [x1, y0], [x1, y1], [x0, y1]], out = []; c.forEach((a, i) => { const b = c[(i + 1) % 4]; for (let k = 0; k < n; k++) out.push(at([a[0] + ((b[0] - a[0]) * k) / n, a[1] + ((b[1] - a[1]) * k) / n])); }); return out; };
  // (given in the wrong order on purpose: the card sorts them out)
  const made = await call('mark_shapes', { map: key, shapes: [
    ...[2, 0, 1].map((i) => ({ kind: 'green', at: at(GREENS[i]), width_m: 27, length_m: 21 })),
    ...[1, 2, 0].map((i) => ({ kind: 'tee', points: box(TEES[i][0] - 6, TEES[i][1] - 3.5, TEES[i][0] + 6, TEES[i][1] + 3.5, 3) })),
    ...[2, 1, 0].map((i) => ({ kind: 'fairway', points: box(FAIRWAYS[i][0] + 2, FAIRWAYS[i][2] - 12, FAIRWAYS[i][1] - 2, FAIRWAYS[i][2] + 12, 8) })),
    { kind: 'green', at: at(GREENS[0]), width_m: 20, length_m: 20 },     // (there already)
    { kind: 'green', at: at([250, 250]), width_m: 200, length_m: 200 },   // (no size for a green)
    { kind: 'tee', at: [-40, 20], width_m: 8, length_m: 8 },              // (off the photo)
  ] });
  assert.match(made.content[0].text, /In all: 3 greens, 3 tees, 3 fairways/);
  assert.match(made.content[0].text, /marked there already/);
  assert.match(made.content[0].text, /no size for a green/);
  assert.match(made.content[0].text, /off the photo/);
  const marks = readMap(dir, key).shapes, span = (s, k) => Math.max(...s.pts.map((p) => p[k])) - Math.min(...s.pts.map((p) => p[k]));
  for (const s of marks.filter((q) => q.kind === 'green')) assert.ok(Math.abs(span(s, 0) - 30) < 2.5 && Math.abs(span(s, 1) - 24) < 2.5, `a green on its edge: ${span(s, 0)} x ${span(s, 1)}`);
  for (const s of marks.filter((q) => q.kind === 'fairway')) assert.ok(Math.abs(span(s, 1) - 30) < 3, `a fairway on its edge: ${span(s, 1)}`);
  assert.ok((await call('view_map_photo', { map: key, x: 250, y: 200, size_m: 300 })).content.some((c) => c.type === 'image'));
  await call('view_map_photo', { map: key, sheet: 99 }, true);

  await call('order_holes', { map: key }, true);      // (no card yet)
  await call('finish_mapping', { map: key, summary: 'x' }, true);
  const len = [0, 1, 2].map((i) => Math.round(Math.hypot(GREENS[i][0] - TEES[i][0], GREENS[i][1] - TEES[i][1]) * 1.09361));
  await call('set_scorecard', { map: key, source: 'https://example.com/card', clubhouse: at([30, 50]), holes: len.map((y, i) => ({ par: 4, index: i + 1, yards: [y - 40, y + 5] })) });
  const order = await call('order_holes', { map: key });
  assert.ok(order.content.some((c) => c.type === 'image'));
  const ids = readMap(dir, key).holes.map((h) => h.green);
  assert.deepEqual(ids, ['g2', 'g3', 'g1'], 'the holes in the card\'s order');
  assert.equal(mapState(dir, key).state, 'open', 'not the player\'s to build yet');
  await call('finish_mapping', { map: key, summary: 'By the card.', doubts: [{ hole: 2, why: 'its tee is in shade' }] });

  // What the game shows; two holes swapped and swapped back
  let st = mapState(dir, key);
  assert.equal(st.state, 'ready');
  assert.deepEqual(st.holes.map((h) => [h.number, h.par, h.card]), len.map((y, i) => [i + 1, 4, y + 5]));
  assert.match(st.holes[1].why, /shade/);
  assert.ok(fs.existsSync(st.picture));
  assert.equal(swapHoles(dir, key, 1, 9), false);
  assert.equal(swapHoles(dir, key, 1, 3), true);
  assert.deepEqual(readMap(dir, key).holes.map((h) => h.green), ['g1', 'g3', 'g2']);
  assert.notEqual(mapState(dir, key).picture, st.picture, 'the picture is drawn again');
  swapHoles(dir, key, 1, 3);
  assert.deepEqual(readMap(dir, key).holes.map((h) => h.green), ids);

  // The layout it's built from: on the ground where the photo has it
  const lay = layoutOf(dir, key);
  assert.equal(lay.holes.length, 3);
  assert.equal(lay.shapes.green.length, 3);
  const g = lay.holes[0].line.at(-1), x = (g[1] - LON) * kLon, y = D - (g[0] - LAT) * kLat;
  assert.ok(Math.hypot(x - GREENS[0][0], y - GREENS[0][1]) < 2, `the 1st's green where it is: ${x}, ${y}`);

  // Built: the big photo goes, and comes back over the same ground when it's wanted again
  mapBuilt(dir, key);
  assert.equal(mapState(dir, key).state, 'built');
  assert.equal(mapState(dir, key).photo, false);
  assert.equal(latestMap(dir), null);
  const was = JSON.parse(fs.readFileSync(path.join(dir, '.mapping', key, 'photo.json'), 'utf8')).B;
  await prepareMap(dir, key, { load: async () => ({ ...(await load()), boundary: [[50, 50], [W, 0], [W, D]] }), fetchPhoto });
  assert.deepEqual(JSON.parse(fs.readFileSync(path.join(dir, '.mapping', key, 'photo.json'), 'utf8')).B, was);
  assert.deepEqual(layoutOf(dir, key), lay);

  // A mark changed after it was finished: not ready till it's put in order again
  await call('mark_shapes', { map: key, remove: ['g3'] });
  assert.equal(mapState(dir, key).state, 'open');
  assert.deepEqual(mapState(dir, key).holes, []);
  // The photo that didn't come is said, and tried again
  dropMap(dir, key);
  openMap(dir, { osmType: 'way', osmId: 77, name: 'Made Up Links' });
  await assert.rejects(prepareMap(dir, key, { load, fetchPhoto: async () => { throw new Error('no photo'); } }), /no photo/);
  assert.equal(mapState(dir, key).error, 'no photo');
  await prepareMap(dir, key, { load, fetchPhoto });
  assert.equal(mapState(dir, key).error, '');
  dropMap(dir, key);
  assert.equal(mapState(dir, key).state, 'none');
  console.log('mapping: ok');
} finally { fs.rmSync(dir, { recursive: true, force: true }); }
