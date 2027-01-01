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
const tool = async (name, args = {}) => { const r = await mcp.call(name, { course: ID, ...args }, 'tester'); return { bad: !!r.isError, text: r.content[0].text }; };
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

fs.rmSync(dir, { recursive: true, force: true });
console.log('course survey: all good');
