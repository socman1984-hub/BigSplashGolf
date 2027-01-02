// A survey of a course by the player's assistant (lib/coursesurvey.js, lib/coursemcp.js): nothing on the
// course changes while it goes on, each finding names a photo that was looked at, it goes on where it was
// left, and buildings wait for a yes.
//   node test/coursesurvey-test.js
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import jpeg from 'jpeg-js';
import { createCourseMcp } from '../lib/coursemcp.js';
import { tallGrassAt } from '../lib/photoref.js';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-survey-'));
const ID = 'Test_Links', base = path.join(dir, ID, ID);
fs.mkdirSync(`${base}.sat`, { recursive: true });
const P = (x, z) => ({ x, y: 0, z });
const hole = (n, tee, green) => ({ HoleNumber: n, Par: 4, Tees: [{ TeeType: 'Black', Position: P(...tee) }, { TeeType: 'GreenCenterPoint', Position: P(...green) }], Pins: [] });
fs.writeFileSync(`${base}.course.json`, JSON.stringify({ CourseName: 'Test Links', CourseLat: 40, CourseLong: -83, DefaultStimp: 10, Holes: [hole(1, [-300, -300], [-300, 0]), hole(2, [100, 100], [300, 300])] }));
fs.writeFileSync(`${base}.real.json`, JSON.stringify({
  geo: { lat: [40, 0, 1 / 111000], lon: [-83, 1 / 85000, 0] }, grid: { minX: -500, minZ: -500, cell: 10, nx: 101, nz: 101 },
  features: { green: [], water: [] }, trees: [], treeRows: [],
}));
const courseNow = () => fs.readFileSync(`${base}.real.json`, 'utf8') + fs.readFileSync(`${base}.course.json`, 'utf8');
// (a picture of its own for each address)
const picture = (shade) => jpeg.encode({ width: 640, height: 480, data: Buffer.alloc(640 * 480 * 4, shade) }, 80).data;
const make = () => createCourseMcp({ coursesDir: dir, version: '1', aerial: async () => ({ aerial: picture(9), map: picture(9) }), download: async (u) => picture(+u.match(/(\d+)\.jpg/)[1]) });
let mcp = make();
const tool = async (name, args = {}) => {
  // (said for every area; what happens without is tested on its own below)
  if (name === 'record_survey') args = { trees_compared: 'as in the photos', ...(args.hole ? {} : { car_parks_compared: 'none' }), ...args };
  const r = await mcp.call(name, { course: ID, ...args }, 'tester'); return { bad: !!r.isError, text: r.content[0].text }; };
const ok = async (name, args) => { const r = await tool(name, args); assert.ok(!r.bad, r.text); return r.text; };
const no = async (name, args, why) => { const r = await tool(name, args); assert.ok(r.bad, `${name} should have been refused`); assert.match(r.text, why); };
const photo = async (n, more = {}) => (await ok('add_reference_photo', { url: `https://example.org/${n}.jpg`, page: 'https://example.org/tour', ...more })).match(/photo (\w+)/)[1];

const p1 = await photo(40, { caption: 'First', hole: 1 }), p2 = await photo(80, { hole: 2 }), other = await photo(120), building = await photo(160);
await no('record_survey', { hole: 1, summary: 'x' }, /No survey is under way/);
await no('survey_course', { do: 'stop' }, /No survey is under way/);

// ---- begun: how to do it, what is first, its photos
const before = courseNow();
let t = await ok('survey_course');
assert.match(t, /^Survey begun/);
assert.match(t, /"next": "hole 1"/);
assert.match(t, new RegExp(`"photos_of_it": \\[\\s*"${p1}"`));
assert.match(t, /No photo, no change/);

// ---- a finding needs a reason and a photo that was looked at
const tree = { type: 'add_tree', x: -250, z: -150, size: 'large', why: 'an oak on the right, none here', sure: 'high' };
const edit = (changes) => tool('edit_course', { note: 'hole 1', changes });
assert.match((await edit([{ ...tree, photos: undefined }])).text, /Nothing to suggest[\s\S]*needs "photos"/);
assert.match((await edit([{ ...tree, photos: [p1] }])).text, /hasn't been looked at/);
assert.match((await edit([{ ...tree, photos: ['nope'] }])).text, /no photo "nope"/);
await ok('view_reference_photo', { photo: p1 });
assert.match((await edit([{ ...tree, why: '', photos: [p1] }])).text, /needs "why"/);
t = (await edit([{ ...tree, photos: [p1] }])).text;
assert.match(t, /^1 changes wait[\s\S]*a survey is under way/);
assert.match((await tool('edit_course', { note: 'now', mode: 'apply', changes: [{ type: 'add_tree', x: 0, z: 0, why: 'seen from above', photos: ['aerial'] }] })).text, /wait for the player/, 'applying waits too');
assert.match((await edit([{ ...tree, photos: [p1] }])).text, /Nothing to suggest[\s\S]*already/, 'not put forward twice');
assert.equal(courseNow(), before, 'nothing on the course changed');

// ---- a photo of another course is set aside, and can't be named after
await ok('view_reference_photo', { photo: other });
await no('record_survey', { hole: 9, summary: 'x' }, /no hole 9/);
await no('record_survey', { hole: 1, summary: '' }, /Give a summary/);
await no('record_survey', { hole: 1, summary: 'x', report_only: [{ text: 'the bunker is bigger', photos: [p2] }] }, /hasn't been looked at/);
t = await ok('record_survey', { hole: 1, summary: 'One tree missing', photos: [p1], unusable: [{ photo: other, why: 'another Test Links, in Ohio' }], report_only: [{ text: 'The left bunker is twice as long', photos: [p1] }] });
assert.match(t, /Next: hole 2/);
assert.match((await edit([{ ...tree, x: 50, z: 50, photos: [other] }])).text, /was set aside/);

// ---- cut short: another program goes on at the next hole, knowing what was looked at
mcp = make();
t = await ok('survey_course');
assert.match(t, /^Going on with the survey/);
assert.match(t, /"areas_done": 1/);
assert.match(t, /"next": "hole 2"/);
await ok('survey_course', { do: 'stop' });
assert.equal(mcp.editors.state(ID).survey.state, 'stopped');
await no('record_survey', { hole: 2, summary: 'x' }, /No survey is under way/);
await ok('survey_course');
await ok('record_survey', { hole: 2, summary: 'No usable photo' });

// ---- buildings: put forward, a yes or a no, and nothing built
await ok('view_reference_photo', { photo: building });
const club = { what: 'the clubhouse', x: 200, z: -200, width_m: 30, depth_m: 15, facing_deg: 370, why: 'a stone one with a green roof', guessed: 'the back', photos: [building], sure: 'medium' };
await no('record_survey', { summary: 'x', buildings: [{ ...club, x: 9000 }] }, /on the course/);
await no('record_survey', { summary: 'x', buildings: [0, 30, 60, 90].map((d) => ({ ...club, x: d })) }, /3 buildings at most/);
assert.equal(mcp.editors.state(ID).pending.length, 2, 'a refused call keeps nothing');
t = await ok('record_survey', { summary: 'The clubhouse is a plain block', buildings: [club, { ...club, what: 'the barn', x: -100 }] });
assert.match(t, /the survey is done/);
assert.match((await tool('survey_course')).text, /has been surveyed/);
let st = mcp.editors.state(ID);
assert.deepEqual([st.survey.state, st.survey.done, st.survey.of, st.survey.notes.length], ['done', 3, 3, 1]);
const [oak, aerialTree, house, barn] = st.pending;
assert.deepEqual([oak.photos, oak.sure, oak.why], [[p1], 'high', tree.why]);
assert.deepEqual(aerialTree.photos, ['aerial']);
assert.deepEqual([house.type, house.build.facing, house.r], ['build', 10, 15]);
assert.match(house.why, /Guessed: the back/);
assert.deepEqual(Object.keys(st.photos).sort(), [p1, building].sort(), 'only the photos that findings name');
assert.equal(st.photos[p1].page, 'https://example.org/tour');
assert.equal(courseNow(), before, 'nothing on the course changed by the whole survey');

let d = mcp.editors.decide(ID, [{ id: house.id, do: 'apply' }, { id: barn.id, do: 'skip' }]);
assert.deepEqual(d, { applied: 0, skipped: 1, left: [], agreed: 1 });
assert.equal(courseNow(), before, 'a yes to a building changes nothing by itself');
assert.match((await tool('survey_course')).text, /"what": "the clubhouse"/);
d = mcp.editors.decide(ID, [{ id: oak.id, do: 'apply' }]);
assert.deepEqual(d, { applied: 1, skipped: 0, left: [] });
st = mcp.editors.state(ID);
assert.deepEqual([st.sets[0].changes[0].photos, st.sets[0].changes[0].sure], [[p1], 'high'], 'the photo stays with the change made');

// ---- after it: changes are made again as asked, and round again keeps the yes
assert.match((await tool('edit_course', { note: 'asked for', changes: [{ type: 'add_tree', x: 90, z: -90 }] })).text, /^Change set/);
t = await ok('survey_course', { do: 'restart', buildings: false });
assert.match(t, /"areas_done": 0/);
assert.match(t, /trees and scenery only/);
assert.equal(mcp.editors.state(ID).survey.builds.length, 1);
await no('record_survey', { summary: 'x', buildings: [club] }, /leave buildings out/);

// ---- tall grass, as the built picture tints it: the photo's own, painted, cleared, and an outline
fs.writeFileSync(path.join(`${base}.sat`, 'heather.json'), JSON.stringify({ minX: 0, maxZ: 10, res: 1, w: 10, h: 10, runs: [12, 3] }));
const tall = tallGrassAt(`${base}.sat`, { tallGrass: [{ pts: [[50, 50], [60, 50]], r: 2 }, { pts: [[3.5, 8.5]], r: 0.6, clear: true }, { pts: [[80, 80], [90, 80], [90, 90], [80, 90]] }] });
assert.deepEqual([[2.5, 8.5], [3.5, 8.5], [4.5, 8.5], [5.5, 8.5], [2.5, 7.5], [55, 51], [55, 53], [85, 85], [95, 85]].map((p) => tall(...p)), [true, false, true, false, false, true, false, true, false]);

// ---- rock formations: their own count, more than one place, and what they need
t = await ok('survey_course', { do: 'restart' });
await ok('view_reference_photo', { photo: building });
const stack = { what: 'the rock off the point', rock: 'sea_stack', x: -200, z: 200, width_m: 18, depth_m: 12, height_m: 6, why: 'dark brown, in blocks', photos: [building, 'aerial'], sure: 'high', also_at: [[-230, 210], [-170, 230]] };
await no('record_survey', { summary: 'x', formations: [{ ...stack, rock: 'castle' }] }, /rock must be one of/);
await no('record_survey', { summary: 'x', formations: [{ ...stack, height_m: 0 }] }, /height_m 0.3 to 60/);
await no('record_survey', { summary: 'x', formations: [{ ...stack, also_at: [[9000, 0]] }] }, /must be on the course/);
await no('record_survey', { summary: 'x', formations: [0, 1, 2, 3, 4, 5, 6].map((i) => ({ ...stack, x: i * 20, also_at: [] })) }, /6 rock formations at most/);
const was = mcp.editors.state(ID).pending.length;
await ok('record_survey', { hole: 1, summary: 'The sea is empty', formations: [stack] });
await ok('record_survey', { hole: 1, summary: 'Said twice', formations: [stack] });
const rock = mcp.editors.state(ID).pending.at(-1);
assert.equal(mcp.editors.state(ID).pending.length, was + 1, 'put forward once');
assert.deepEqual([rock.type, rock.build.height, rock.build.places.length], ['build', 6, 3]);
assert.match(rock.text, /18 x 12 m and 6 m high, in 3 places/);
assert.equal(mcp.editors.decide(ID, [{ id: rock.id, do: 'apply' }]).agreed, 1);

// ---- a model of the player's stands there: not put forward again
const game = path.join(dir, 'game');
fs.mkdirSync(path.join(game, ID), { recursive: true });
fs.writeFileSync(path.join(game, ID, 'play.json'), '{}');
fs.writeFileSync(path.join(game, ID, 'structures.json'), JSON.stringify({ buildings: [{ id: 'a', type: 'mod:x/clubhouse', x: 203, z: -200, yaw: 0, width: 30, depth: 20 }] }));
mcp = createCourseMcp({ coursesDir: dir, version: '1', gameDir: game, aerial: async () => ({ aerial: picture(9), map: picture(9) }) });
await ok('survey_course', { do: 'restart' });
await ok('view_reference_photo', { photo: building });
await no('record_survey', { summary: 'x', buildings: [{ ...club, x: 199 }] }, /mod:x\/clubhouse is put up there already/);

// ---- what the player said yes to, built: handed over one at a time, checked, and put forward with a picture
const mods = path.join(dir, 'Mods'), put = () => JSON.parse(fs.readFileSync(path.join(game, ID, 'structures.json'), 'utf8')).buildings;
fs.writeFileSync(path.join(game, ID, 'structures.json'), '{"buildings":[]}');
fs.mkdirSync(path.join(mods, 'Test Links', 'objects'), { recursive: true });
fs.writeFileSync(path.join(mods, 'Test Links', 'objects', 'clubhouse.glb'), 'the player\'s own');
mcp = createCourseMcp({ coursesDir: dir, version: '1', gameDir: game, modsDir: mods, aerial: async () => ({ aerial: picture(9), map: picture(9) }) });
const glb = (w, h, d, more = {}, count = 300) => {
  const j = Buffer.from(JSON.stringify({ scenes: [{ nodes: [0] }], nodes: [{ mesh: 0 }], meshes: [{ primitives: [{ attributes: { POSITION: 0 } }] }], accessors: [{ min: [-w / 2, 0, -d / 2], max: [w / 2, h, d / 2], count }], ...more })), b = Buffer.alloc(20);
  b.writeUInt32LE(0x46546c67, 0); b.writeUInt32LE(2, 4); b.writeUInt32LE(20 + j.length, 8); b.writeUInt32LE(j.length, 12); b.writeUInt32LE(0x4e4f534a, 16);
  return Buffer.concat([b, j]);
};
const list = () => mcp.editors.state(ID).survey.builds.map((b) => b.stands);
assert.deepEqual(list(), ['to build', 'to build']);
const files = (s) => [...s.matchAll(/to exactly:\n\s+(.+)/g)].map((m) => m[1]);
t = await ok('model_next');
const cid = t.match(/^id: (\w+)/m)[1], [cglb, cpic] = files(t);
assert.match(t, /the clubhouse[\s\S]*Never use a photo from the web as a texture[\s\S]*After this one: 1 more/);
assert.match(cglb, /Test Links\/buildings\/clubhouse_2\.glb$/, 'never over a model that was there already');
assert.ok(fs.existsSync(path.dirname(cglb)) && fs.existsSync(path.dirname(cpic)), 'folders ready for Blender');
assert.equal(files(await ok('model_next'))[0], cglb, 'the same name every time');
const offer = (id, more = {}) => ({ id, do: 'offer', ...more });
await no('offer_model', { id: 'nope', do: 'check' }, /No "nope" on the list/);
await no('offer_model', offer(cid), /No model at/);
fs.writeFileSync(cglb, 'not a model');
await no('offer_model', offer(cid), /can't be read/);
fs.writeFileSync(cglb, glb(club.width_m, 6, club.depth_m, { extensionsRequired: ['KHR_draco_mesh_compression'] }));
await no('offer_model', offer(cid), /compressed/);
fs.writeFileSync(cglb, glb(club.width_m, 6, club.depth_m));
await no('offer_model', offer(cid), /No picture at/);
fs.writeFileSync(cpic, picture(70));
const seen = await mcp.call('offer_model', { course: ID, id: cid, do: 'check' }, 'tester');
assert.equal(seen.content.filter((x) => x.type === 'image').length, 2, 'the render beside its photo');
assert.deepEqual(list(), ['to build', 'to build'], 'a check puts nothing forward');
fs.writeFileSync(cglb, glb(club.width_m, 6, club.depth_m, {}, 600000));
await no('offer_model', offer(cid), /200000 triangles/);
fs.writeFileSync(cglb, glb(club.width_m * 100, 6, club.depth_m));
await no('offer_model', offer(cid), /can't use|Put its size/);
fs.writeFileSync(cglb, glb(club.width_m, 6, club.depth_m));
await no('offer_model', offer(cid, { places: [{ x: 0, z: 0 }] }), /more than 15 m/);
assert.match(await ok('offer_model', offer(cid, { guessed: 'the back' })), /waits for the player[\s\S]*1 more to build/);
await ok('offer_model', offer(cid, { guessed: 'the back' }));
st = mcp.editors.state(ID);
let models = st.pending.filter((q) => q.type === 'place_model');
assert.equal(models.length, 1, 'put forward again: in the place of the first');
assert.equal(models[0].photos[0], `model_${cid}`);
assert.equal(st.photos[`model_${cid}`].file, `model_${cid}.png`);
assert.deepEqual([list()[0], put().length], ['waiting', 0], 'nothing stands before the yes');
await no('model_next', { id: cid, do: 'drop' }, /waiting for the player/);
mcp.editors.decide(ID, [{ id: models[0].id, do: 'skip' }]);
assert.equal(list()[0], 'not up');
// (the walls' outline: checked, kept with the change, and the right way round on the course)
const [hw, hd] = [club.width_m / 2, club.depth_m / 2], walls = [[-hw, -hd], [hw, -hd], [hw, 0], [-hw, 0]];
await no('offer_model', offer(cid, { outline: [[0, 0], [1, 1]] }), /3 to 60/);
await no('offer_model', offer(cid, { outline: walls.map(([x, y]) => [x * 2, y]) }), /outside the model/);
await ok('offer_model', offer(cid, { outline: walls }));
models = mcp.editors.state(ID).pending.filter((q) => q.type === 'place_model');
mcp.editors.decide(ID, [{ id: models[0].id, do: 'apply' }]);
assert.deepEqual(put()[0].shape.map((q) => q.map((v) => v + 0)), [[0.5, 0.5], [-0.5, 0.5], [-0.5, 0], [0.5, 0]]);
await ok('undo_changes');
assert.deepEqual([list()[0], put().length], ['not up', 0], 'undo takes it down');

// (a rock in the sea: the water on it, its places turned each time, and an answer for each)
t = await ok('model_next');
const rid = t.match(/^id: (\w+)/m)[1], [rglb, rpic] = files(t);
assert.match(t, /rock off the point[\s\S]*waterline is at height 4\.3, and the top at about 10\.3[\s\S]*After this one: 0 more/);
assert.match(rglb, /Test Links\/objects\/rock_off_the_point\.glb$/);
fs.writeFileSync(rglb, glb(12, 10, 18)); fs.writeFileSync(rpic, picture(60));
assert.match((await tool('offer_model', { id: rid, do: 'check' })).text, /turned a quarter round/);
fs.writeFileSync(rglb, glb(18, 10.3, 12));
assert.match(await ok('offer_model', offer(rid)), /That was the last one/);
models = mcp.editors.state(ID).pending.filter((q) => q.type === 'place_model');
assert.deepEqual([models.length, new Set(models.map((q) => q.change.facing_deg)).size], [3, 3]);
mcp.editors.decide(ID, models.map((q, i) => ({ id: q.id, do: i ? 'apply' : 'skip' })));
assert.deepEqual([list()[1], put().length], ['up', 2]);
assert.match(await ok('model_next'), /Nothing is left to build[\s\S]*not up[\s\S]*ask them what to change/);
assert.match(await ok('model_next', { id: cid }), /only go on if the player asked for a change/);
await ok('model_next', { id: cid, do: 'drop' });
assert.deepEqual(list(), ['up']);

// ---- an area isn't done until its trees are compared, nor the grounds until the car parks are
await ok('survey_course', { do: 'restart' });
await no('record_survey', { hole: 1, summary: 'x', trees_compared: '' }, /Compare the trees/);
await no('record_survey', { summary: 'x', car_parks_compared: '' }, /Compare every car park/);

// ---- car parks: the map's, one reshaped, one new, one taken out, each refused where it can't be one
const real = () => JSON.parse(fs.readFileSync(`${base}.real.json`, 'utf8')), sq = (x, z, s) => [[x, z], [x + s, z], [x + s, z + s], [x, z + s]];
fs.writeFileSync(path.join(`${base}.sat`, 'parking.json'), JSON.stringify({ lots: [{ pts: [...sq(0, -100, 30), [0, -100]], surface: 'asphalt' }, { pts: sq(100, -100, 30), surface: 'gravel' }], aisles: [], spaces: [] }));
fs.writeFileSync(`${base}.real.json`, JSON.stringify({ ...real(), features: { ...real().features, green: [{ pts: sq(-310, -10, 20) }] } }));
mcp = createCourseMcp({ coursesDir: dir, version: '1', gameDir: game, modsDir: mods, aerial: async () => ({ aerial: picture(9), map: picture(9) }) });
assert.deepEqual(JSON.parse(await ok('get_course')).car_parks.map((l) => [l.x, l.z, l.square_metres, l.surface]), [[15, -85, 900, 'asphalt'], [115, -85, 900, 'gravel']]);
assert.match(await ok('view_course_area', { x: 60, z: -85, size_m: 200, layer: 'both' }), /Car parks it has \(blue\): asphalt, 900 square metres/);
const lot = (more) => ({ type: 'set_parking', why: 'the aerial photo', photos: ['aerial'], sure: 'high', ...more });
const noLot = async (more, why) => assert.match((await edit([lot(more)])).text, why);
await noLot({ points: sq(0, 0, 5) }, /25 square metres/);
await noLot({ points: [[0, 0], [30, 30], [30, 0], [0, 30]] }, /crosses itself/);
await noLot({ points: sq(-312, -12, 24) }, /lies on a green|there is/);
await noLot({ points: sq(3, -98, 30) }, /a car park there already/);
await noLot({ x: 15, z: -85, points: sq(0, -100, 30) }, /that shape already/);
await noLot({ x: 400, z: 400, remove: true }, /no car park at/);
t = (await edit([lot({ x: 15, z: -85, points: sq(4, -100, 40) }), lot({ x: 115, z: -85, remove: true }), lot({ points: sq(200, 0, 25), surface: 'grass' })])).text;
assert.match(t, /^3 changes wait[\s\S]*reshaped: 1600 square metres, was 900/);
assert.equal(real().features.parking, undefined, 'nothing changed before the yes');
const parks = mcp.editors.state(ID).pending.filter((q) => q.type === 'set_parking');
assert.deepEqual(mcp.editors.decide(ID, parks.map((q) => ({ id: q.id, do: 'apply' }))).applied, 3);
assert.deepEqual(real().features.parking, [{ pts: sq(4, -100, 40), surface: 'asphalt' }, { pts: sq(200, 0, 25), surface: 'grass' }]);
const parkSet = mcp.editors.state(ID).sets[0].id;
mcp.editors.one(ID, { set: parkSet, change: 1, do: 'remove' });
assert.equal(real().features.parking.length, 3, 'one of them taken back: the lot is there again');
await ok('undo_changes', { id: parkSet });
assert.equal(real().features.parking, undefined, 'all of it taken back: the map\'s own again');

// (a lot someone drew is filled with bays, and where the photo's cars are; the map's own keeps to its aisle)
const { layoutParking } = await import('../public/js/parking.js');
const big = [[0, 0], [96, 26], [87, 58], [-9, 32]], oneAisle = [{ pts: [[-4, 16], [91, 42]] }], lay = (drawn, score) => layoutParking({ lots: [{ pts: big, ...(drawn ? { drawn } : {}) }], aisles: oneAisle, spaces: [] }, score);
const lineOnly = lay(false).length, full = lay(true).length;
assert.ok(lineOnly > 20 && full > lineOnly * 1.4, `${lineOnly} bays along the aisle, ${full} in the whole lot`);
// (cars in rows along the lot's edge, the first 3 m in from it: the bays go there, not where the pattern starts)
const way = Math.atan2(26, 96), across = (b) => -b.x * Math.sin(way) + b.z * Math.cos(way);
const fitted = lay(true, (li, list) => list.filter((b) => Math.abs(across(b) - 3.9) < 0.5 || Math.abs(across(b) - 15.9) < 0.5).length);
assert.ok(fitted.filter((b) => Math.abs(across(b) - 3.9) < 0.5).length > 25 && fitted.filter((b) => Math.abs(across(b) - 15.9) < 0.5).length > 25);

// ---- trees that stand in the game: their kind and height put right where they stand
const G = (n) => path.join(game, ID, n), design = () => JSON.parse(fs.readFileSync(G('trees_design.json'), 'utf8'));
const stand = [[-200, -200, 'oak', 10], [-190, -200, 'oak', 20], [-180, -200, 'pine', 15], [300, -300, 'oak', 12]];
fs.writeFileSync(G('play.json'), JSON.stringify({ trees: stand.map(([x, z, k]) => [x, z, 1, 0.3, k, 0, 1, 1, 1]) }));
fs.writeFileSync(G('trees.json'), JSON.stringify(stand.map(([, , kind, h]) => ({ kind, h: h * 100 }))));
const mine = { x: 300, z: -300, hue: 10, size: 1.5 };   // (the player's own edit)
fs.writeFileSync(G('trees_design.json'), JSON.stringify({ version: 1, species: { oak: { model: 'auto', size: 1, density: 1 } }, trees: [mine], rockEdits: [{ x: 1, z: 1 }] }));
const fresh = () => createCourseMcp({ coursesDir: dir, version: '1', gameDir: game, modsDir: mods, aerial: async () => ({ aerial: picture(9), map: picture(9) }) });
mcp = fresh();
assert.match(await ok('view_course_area', { x: -190, z: -200, size_m: 100, layer: 'built' }), /Their kinds in the game: 2 oak \(10-20 m\), 1 pine \(15 m\)\. One by one: oak 10 m at pixel/);
const wood = (more) => ({ type: 'set_trees', x: -190, z: -200, radius_m: 30, why: 'pines in the photo', photos: ['aerial'], ...more });
const noWood = async (more, why) => assert.match((await edit([wood(more)])).text, why);
await noWood({}, /say what they should be/);
await noWood({ species: 'conifer' }, /one species, not a mix/);
await noWood({ species: 'birch', from: ['elm'] }, /no elm within 30 m.*there are 2 oak/);
await noWood({ species: 'pine', from: ['pine'] }, /are that already/);
await noWood({ model: 'mod:no/trees/such' }, /no tree model/);
await ok('survey_course', { do: 'stop' });
t = (await edit([wood({ species: 'pine', from: ['oak'], height_m: 18 }), wood({ x: 300, z: -300, species: 'birch' })])).text;
assert.match(t, /2 trees within 30 m of \(-190, -200\) \(2 oak \(10-20 m\)\) now pine, about 18 m high/);
assert.deepEqual(design().trees, [{ ...mine, kind: 'birch' }, { x: -200, z: -200, kind: 'pine', size: 1.2 }, { x: -190, z: -200, kind: 'pine', size: 1.2 }]);
assert.deepEqual(design().rockEdits, [{ x: 1, z: 1 }], 'the rest of the player\'s design is as it was');
assert.equal(mcp.editors.state(ID).sets[0].changes[0].undo.trees, 2);
assert.match((await edit([wood({ height_m: 3 })])).text, /m high \(not 3: a tree can be made 0\.4 to 2\.5 times/);
await ok('undo_changes');
// (one the player has changed since is theirs)
fs.writeFileSync(G('trees_design.json'), JSON.stringify({ ...design(), trees: design().trees.map((e) => (e.x === -190 ? { ...e, kind: 'elm' } : e)) }));
mcp = fresh();
await ok('undo_changes');
assert.deepEqual(design().trees, [mine, { x: -190, z: -200, kind: 'elm', size: 1.2 }]);
// (lists that disagree: nothing is touched)
fs.writeFileSync(G('trees.json'), '[]');
mcp = fresh();
assert.match((await edit([wood({ species: 'birch' })])).text, /tree lists disagree/);
fs.writeFileSync(G('trees.json'), JSON.stringify(stand.map(([, , kind, h]) => ({ kind, h: h * 100 }))));
mcp = fresh();

// (a lone tree in a fairway can be planted, one on a green can't)
{ const before = fs.readFileSync(`${base}.real.json`, 'utf8'), had = fs.readFileSync(G('trees_design.json'), 'utf8'), rj = JSON.parse(before), sq = (x, z) => [[x - 20, z - 20], [x + 20, z - 20], [x + 20, z + 20], [x - 20, z + 20]];
  rj.features = { ...rj.features, fairway: [{ hole: false, pts: sq(50, 400) }], green: [...(rj.features.green || []), { hole: false, pts: sq(150, 400) }] };
  fs.writeFileSync(`${base}.real.json`, JSON.stringify(rj));
  mcp = fresh();
  const plant = (x) => edit([{ type: 'set_trees', add_at: [[x, 400]], species: 'sycamore', height_m: 22, why: 'a lone tree', photos: ['aerial'] }]);
  assert.match((await plant(150)).text, /is on a green/);
  assert.match((await plant(50)).text, /1 new sycamore tree about 22 m high/);
  assert.equal(design().trees.at(-1).height, 22, 'a lone tree is as tall as asked');
  fs.writeFileSync(`${base}.real.json`, before);
  fs.writeFileSync(G('trees_design.json'), had);
  mcp = fresh(); }

// ---- a kind of tree the game hasn't got: agreed, modelled, shown, drawn
await ok('survey_course', { do: 'restart' });
await ok('view_reference_photo', { photo: building });
const stone = { what: 'Italian stone pine', like: 'pine', height_m: 14, crown_m: 11, where: [{ x: -195, z: -200, radius_m: 8, height_m: 12 }], add_at: [[-120, -120]], all_of: 'pine', why: 'flat parasol crowns', photos: [building], sure: 'high' };
await no('record_survey', { hole: 1, summary: 'x', new_trees: [{ ...stone, what: 'Pine' }] }, /the simulator has that one/);
await no('record_survey', { hole: 1, summary: 'x', new_trees: [{ ...stone, like: 'stone pine' }] }, /like must be/);
await no('record_survey', { hole: 1, summary: 'x', new_trees: [{ ...stone, where: [{ x: 0, z: 400, radius_m: 5 }] }] }, /add_at is for ones/);
await no('record_survey', { hole: 1, summary: 'x', new_trees: [{ ...stone, all_of: undefined, where: [], add_at: [] }] }, /say where/);
await ok('record_survey', { hole: 1, summary: 'Stone pines', new_trees: [stone] });
await ok('record_survey', { hole: 1, summary: 'Said twice', new_trees: [stone] });
const kinds = mcp.editors.state(ID).pending.filter((q) => q.build?.tree);
assert.equal(kinds.length, 1, 'put forward once');
assert.match(kinds[0].text, /^Model in Blender: Italian stone pine, about 14 m high, for 4 trees \(every pine on the course and more\)/);
mcp.editors.decide(ID, [{ id: kinds[0].id, do: 'apply' }]);
t = await ok('model_next');
const tid = t.match(/^id: (\w+)/m)[1], [tglb, tpic] = files(t);
assert.match(t, /Model this tree[\s\S]*alphaMode MASK[\s\S]*Never use a photo from the web as a texture/);
assert.match(tglb, /Test Links\/trees\/italian_stone_pine\.glb$/);
fs.writeFileSync(tpic, picture(50));
fs.writeFileSync(tglb, glb(11, 40, 11));
await no('offer_model', offer(tid), /Put its size right/);
fs.writeFileSync(tglb, glb(11, 14, 11, {}, 180000));
await no('offer_model', offer(tid), /50000 at most for a tree/);
fs.writeFileSync(tglb, glb(11, 14, 11));
assert.match((await tool('offer_model', { id: tid, do: 'check' })).text, /need cards with an alpha mask/);
fs.writeFileSync(tglb, glb(11, 14, 11, { materials: [{ alphaMode: 'MASK' }] }));
const beforeTrees = fs.readFileSync(G('trees_design.json'), 'utf8');
assert.match(await ok('offer_model', offer(tid)), /waits for the player/);
await ok('offer_model', offer(tid));
assert.equal(fs.readFileSync(G('trees_design.json'), 'utf8'), beforeTrees, 'no tree changes before the yes');
models = mcp.editors.state(ID).pending.filter((q) => q.type === 'set_trees');
assert.deepEqual(models.map((q) => q.text.replace(/, \d+ yards.*/, '')), ['Draw 1 tree as Italian stone pine (every pine on the course)', 'Draw 2 trees as Italian stone pine', 'Plant 1 tree as Italian stone pine']);
assert.equal(models[0].photos[0], `model_${tid}`);
assert.equal(list().at(-1), 'waiting');
mcp.editors.decide(ID, models.map((q) => ({ id: q.id, do: 'apply' })));
const MODEL = 'mod:Test Links/trees/italian_stone_pine', drawn = design();
assert.equal(drawn.species.pine.model, MODEL);
assert.deepEqual(drawn.trees.filter((e) => e.model).map((e) => [e.x, e.z, !!e.added, e.kind, e.model]), [[-190, -200, false, 'pine', MODEL], [-200, -200, false, 'pine', MODEL], [-120, -120, true, 'pine', MODEL]]);
assert.equal(Math.round(design().trees.filter((e) => e.x < -185 && !e.added).reduce((n, e) => n + { '-200': 10, '-190': 20 }[e.x] * e.size, 0) / 2), 12, 'and as tall as was said');
assert.equal(list().at(-1), 'up');
await ok('undo_changes');
assert.deepEqual([design().species.pine.model, design().trees], ['auto', JSON.parse(beforeTrees).trees]);
assert.equal(list().at(-1), 'not up');

fs.rmSync(dir, { recursive: true, force: true });
console.log('course survey: all good');
