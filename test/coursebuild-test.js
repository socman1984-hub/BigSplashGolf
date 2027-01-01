// What the player's assistant can put up, change, move and take out on a course (lib/coursebuild.js):
// buildings, fences, walls, roads, bridges and the outlines of greens, bunkers and the rest - each waiting
// for a yes, and each taken back to exactly what was there. And modelling things without a survey.
//   node test/coursebuild-test.js
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createCourseMcp } from '../lib/coursemcp.js';
import { footprint, fromOutline } from '../lib/coursebuild.js';
import { addWishes } from '../lib/photoref.js';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-build-')), ID = 'Test_Links';
const src = path.join(dir, 'src'), game = path.join(dir, 'game'), mods = path.join(dir, 'mods'), base = path.join(src, ID, ID);
for (const d of [`${base}.sat`, path.join(game, ID), mods]) fs.mkdirSync(d, { recursive: true });
fs.writeFileSync(path.join(game, ID, 'play.json'), '{}');
const P = (x, z) => ({ x, y: 0, z }), box = (x, z, w, d) => [[x - w / 2, z - d / 2], [x + w / 2, z - d / 2], [x + w / 2, z + d / 2], [x - w / 2, z + d / 2]];
fs.writeFileSync(`${base}.course.json`, JSON.stringify({ CourseName: 'Test Links', CourseLat: 40, CourseLong: -83, DefaultStimp: 10, Holes: [{ HoleNumber: 1, Par: 4, Tees: [{ TeeType: 'Black', Position: P(-300, -300) }, { TeeType: 'GreenCenterPoint', Position: P(-300, 0) }], Pins: [{ Position: P(-305, 4) }] }] }));
fs.writeFileSync(`${base}.real.json`, JSON.stringify({
  geo: { lat: [40, 0, 1 / 111000], lon: [-83, 1 / 85000, 0] }, grid: { minX: -500, minZ: -500, cell: 10, nx: 101, nz: 101 },
  features: { green: [{ hole: false, pts: box(-300, 0, 30, 30) }], bunker: [{ hole: false, pts: box(-260, 0, 8, 8), fit: 2, osm: [1] }], water: [{ hole: false, pts: box(100, 100, 60, 40) }] }, trees: [], treeRows: [],
}));
fs.writeFileSync(`${base}.sat/buildings.json`, JSON.stringify([{ pts: box(0, -200, 12, 9) }, { pts: box(60, -200, 20, 10), kind: 'barn' }]));
const mcp = createCourseMcp({ coursesDir: src, gameDir: game, modsDir: mods, version: '1' });
const call = async (name, args = {}) => { const r = await mcp.call(name, { course: ID, ...args }, 'tester'); return { bad: !!r.isError, text: r.content[0].text }; };
const edit = async (...changes) => (await call('edit_course', { note: 't', changes })).text;
const read = (f) => { try { return JSON.parse(fs.readFileSync(path.join(game, ID, f), 'utf8')); } catch { return null; } };
const S = () => read('structures.json') || { buildings: [], lines: [] }, B = () => read('bridges.json') || { bridges: [] }, F = () => JSON.parse(fs.readFileSync(`${base}.real.json`, 'utf8')).features;
const takeOut = (index = 0) => mcp.editors.one(ID, { set: mcp.editors.state(ID).sets.find((s) => !s.undone).id, change: index, do: 'remove' });

// ---- an outline and its corners: the same ground, whichever way the front looks
const L = [[10, 10], [30, 10], [30, 18], [20, 18], [20, 26], [10, 26]];
for (const facing of [undefined, 0, 95, 180, 268]) {
  const b = fromOutline(L, facing), q = footprint(b);
  q.forEach((p, i) => assert.ok(Math.hypot(p[0] - L[i][0], p[1] - L[i][1]) < 0.05, `corner ${i} facing ${facing}`));
  if (facing !== undefined) assert.ok(Math.abs(((b.yaw - facing + 540) % 360) - 180) <= 45, `${b.yaw} for ${facing}`);
}
assert.ok(!fromOutline(box(0, 0, 20, 10)).shape, 'a rectangle needs no shape');

// ---- a new house, and what is wrong with one
assert.match(await edit({ type: 'put_building', building: 'house', x: 200, z: -100, width_m: 18, depth_m: 12, facing_deg: 90, storeys: 2, style: 'Farmhouse' }), /a two-storey Farmhouse house put up at \(200, -100\), 18 x 12 m, its front facing 90/);
const house = S().buildings[0];
assert.equal(house.type, 'house'); assert.equal(house.yaw, 90); assert.equal(house.storeys, 2); assert.ok(house.seed > 0);
assert.match(await edit({ type: 'put_building', building: 'house', x: 205, z: -110 }), /a house stands there already/);
assert.match(await edit({ type: 'put_building', building: 'house', x: -300, z: 0 }), /would stand on a green/);
assert.match(await edit({ type: 'put_building', building: 'shed', x: 300, z: 0, width_m: 30 }), /width_m of a shed must be 2 to 12/);
assert.match(await edit({ type: 'put_building', x: 300, z: 0, width_m: 30 }), /say what goes there/);
assert.match(await edit({ type: 'put_building', building: 'house', x: 498, z: 0 }), /off the course/);

// ---- changed, turned, moved, taken out; each taken back alone
assert.match(await edit({ type: 'put_building', x: 200, z: -100, building: 'barn', to: [220, -60] }), /moved to \(220, -60\)/);
assert.deepEqual([S().buildings.length, S().buildings[0].type, S().buildings[0].id], [1, 'barn', house.id]);
takeOut();
assert.deepEqual(S().buildings, [house], 'as it was');
await edit({ type: 'put_building', x: 200, z: -100, remove: true });
assert.equal(S().buildings.length, 0);
takeOut();
assert.deepEqual(S().buildings, [house]);

// ---- the map's own: changed (one of ours in its place), moved, taken out, put back
assert.match(await edit({ type: 'put_building', x: 1, z: -199, storeys: 2 }), /the house at .* is now a two-storey house, 12 x 9 m/);
assert.deepEqual(S().gone, ['0,-200']);
assert.match(await edit({ type: 'put_building', x: 60, z: -200, to: [60, -240] }), /the barn at .* moved/);
assert.match((await call('get_course')).text, /"count": 0/, 'neither of the map\'s is listed as standing');
assert.match((await call('undo_changes')).text, /Taken back/);
assert.match((await call('undo_changes')).text, /Taken back/);
assert.equal(S().gone, undefined);
await edit({ type: 'put_building', x: 60, z: -200, remove: true });
assert.deepEqual(S().gone, ['60,-200']);
takeOut();
assert.equal(S().gone, undefined);

// ---- fences, roads and the walls along a pond
assert.match(await edit({ type: 'put_line', line: 'wood_fence', points: [[200, 0], [240, 0], [240, 30]] }), /wooden post-and-rail fence 70 m long/);
assert.match(await edit({ type: 'put_line', line: 'street', points: [[-330, 0], [-270, 0]] }), /would run over a green/);
assert.match(await edit({ type: 'put_line', x: 220, z: 1, line: 'stone_wall' }), /is now a stone wall 70 m/);
assert.equal(S().lines[0].look, 'stone');
takeOut();
assert.equal(S().lines[0].look, 'wood');
assert.match(await edit({ type: 'put_line', line: 'stone_pond_wall', points: [[200, 0], [240, 0]] }), /at the edge of the same pond/);
assert.match(await edit({ type: 'put_line', line: 'stone_pond_wall', points: [[75, 80], [125, 80]] }), /a stone wall along the water/);
assert.deepEqual(B().wallsAdded, [{ ax: 75, az: 80, bx: 125, bz: 80, look: 'stone' }]);
takeOut();
assert.equal(B().wallsAdded, undefined);

// ---- bridges: both ends on the bank, and standing on the ground
assert.match(await edit({ type: 'put_bridge', from_end: [100, 78], to_end: [100, 110] }), /is in the water: put it on the bank/);
assert.match(await edit({ type: 'put_bridge', from_end: [100, 78], to_end: [100, 122], look: 'wood' }), /wood footbridge 44 m long/);
assert.equal(B().bridges[0].ground, true);
assert.match(await edit({ type: 'put_bridge', from_end: [101, 122], to_end: [101, 78] }), /a bridge is there already/);
assert.match(await edit({ type: 'put_bridge', x: 100, z: 100, look: 'japanese' }), /is now a stone arch footbridge/);
assert.equal(B().bridges[0].shape, 'arch');
takeOut();
assert.equal(B().bridges[0].look, 'wood');
assert.match((await call('get_course')).text, /"bridges": \[\s*\{\s*"from": \[\s*100,\s*78/);

// ---- outlines: a bunker drawn again and a new one; a green keeps its pins
const was = F().bunker;
assert.match(await edit({ type: 'set_shape', shape: 'bunker', x: -260, z: 0, points: box(-260, 0, 16, 8) }), /drawn again: 128 square metres, was 64/);
assert.deepEqual([F().bunker[0].fit, F().bunker[0].src, F().bunker[0].osm], ['user', 'user', undefined]);
takeOut();
assert.deepEqual(F().bunker, was);
await edit({ type: 'set_shape', shape: 'bunker', points: box(-240, 30, 10, 10) });
assert.equal(F().bunker.length, 2);
await call('undo_changes');
assert.deepEqual(F().bunker, was);
assert.match(await edit({ type: 'set_shape', shape: 'green', x: -300, z: 0, points: box(-290, 0, 20, 20) }), /hole 1 has a pin/);
assert.match(await edit({ type: 'set_shape', shape: 'green', x: -300, z: 0, remove: true }), /can't be taken out/);

// ---- put forward first: nothing changes until the yes, and then just that
const before = JSON.stringify([S(), B(), F()]);
t(await call('edit_course', { note: 's', mode: 'suggest', changes: [{ type: 'put_building', building: 'shed', x: 300, z: 100 }, { type: 'put_bridge', x: 100, z: 100, remove: true }, { type: 'set_shape', shape: 'bunker', points: box(-240, 30, 10, 10) }] }), /^3 changes wait/);
function t(r, re) { assert.match(r.text, re); }
assert.equal(JSON.stringify([S(), B(), F()]), before);
const waits = mcp.editors.state(ID).pending;
assert.ok(waits.every((p) => p.x !== undefined), 'each can be shown on the map');
assert.deepEqual(mcp.editors.decide(ID, waits.map((p) => ({ id: p.id, do: 'apply' }))).applied, 3);
assert.deepEqual([S().buildings.length, B().bridges.length, F().bunker.length], [2, 0, 2]);
await call('undo_changes');
assert.equal(JSON.stringify([S(), B(), F()]), before);

// ---- things to model without a survey: the wish list done
addWishes(`${base}.sat`, [{ what: 'Turf fans' }, { what: 'A hill' }], 'tester');
t(await call('get_wish_list'), /Turf fans[\s\S]*You can build most things now/);
const fan = { what: 'Turf fan', places: [{ x: -280, z: 20, facing_deg: 225 }, { x: -320, z: 20, facing_deg: 135 }], width_m: 1.6, depth_m: 1.2, height_m: 3.5, why: 'two beside the green', photos: ['aerial'] };
t(await call('suggest_models', { objects: [{ ...fan, places: [] }] }), /1 to 40 spots/);
t(await call('suggest_models', { objects: [fan] }), /1 waits for the player's yes/);
t(await call('suggest_models', { objects: [fan] }), /Nothing new/);
const build = mcp.editors.state(ID).pending.find((p) => p.type === 'build');
assert.match(build.text, /Turf fan, 1.6 x 1.2 m and 3.5 m high, in 2 places/);
assert.equal(mcp.editors.decide(ID, [{ id: build.id, do: 'apply' }]).agreed, 1);
t(await call('model_next'), /Build this in Blender[\s\S]*Turf fan[\s\S]*objects\/turf_fan\.glb/);
t(await call('suggest_models', { player_asked: true, objects: [{ ...fan, what: 'Windmill' }] }), /On the list: Windmill/);
assert.equal(mcp.editors.state(ID).survey.builds.length, 2);
t(await call('tick_wishes', { done: ['turf FANS'] }), /1 taken off/);
t(await call('tick_wishes', { done: ['turf fans'] }), /None of those/);
assert.equal(mcp.editors.state(ID).wishlist.count, 1);
t(await call('survey_course'), /^Survey begun/);
assert.equal(mcp.editors.state(ID).survey.builds.length, 2, 'a survey after keeps what was agreed');

fs.rmSync(dir, { recursive: true, force: true });
console.log('coursebuild: all good');
