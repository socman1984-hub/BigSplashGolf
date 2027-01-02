// How far a course in the queue is, as the game's bar shows it (lib/queue.js)
import assert from 'node:assert';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { addToQueue, buildProgress, initQueue, queueState, shownOf } from '../lib/queue.js';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-queue-')), wait = (ms = 3) => new Promise((r) => setTimeout(r, ms));
const ok = (what) => console.log(`ok   ${what}`);

// a build's own, in both the orders the steps come in
for (const order of [['imagery', 'paths', 'buildings', 'parking', 'roads'], ['paths', 'buildings', 'parking', 'roads', 'imagery']]) {
  const far = buildProgress(), all = [far('Starting')];
  for (const step of ['boundary', 'features', 'holes', 'elevation', 'terrain', ...order]) {
    all.push(far('', { step }));
    for (let i = 1; i <= 30; i++) all.push(step === 'elevation' ? far('', { step, at: i, total: 30 }) : far(`${step} ${i}`));
  }
  assert.ok(all.every((v, i) => v >= 0 && v <= 1 && (!i || v >= all[i - 1])), 'it never goes back');
  assert.ok(all.at(-1) > 0.85, 'near its end at the end');
}
const odd = buildProgress(), was = odd('', { step: 'imagery' });
assert.ok(odd('', { step: 'nonsense' }) >= was && odd('', { step: 'boundary' }) >= was && Number.isFinite(odd('', { at: 3, total: 0 })));
const photo = buildProgress(), pieces = [photo('', { step: 'imagery' }), ...[1, 2, 3, 4].map((n) => photo(`Downloading aerial imagery ${n}/4 (Esri)…`)), photo('Aerial imagery ready.')];
assert.ok(pieces.every((v, i) => !i || v > pieces[i - 1] + 0.03), `each piece of the photo moves it on: ${pieces}`);
ok('a build moves forward only, whatever order its steps come in');

// the whole of it: built, then got ready for the game
const seen = [], look = () => seen.push(queueState().items.at(-1));
initQueue(path.join(dir, 'queue.json'), {
  exportBusy: () => false, cancelExport() {},
  async build(args) { await wait(); return { courseId: `built${args.osmId}` }; },
  async update(id, log) { for (const step of ['features', 'elevation', 'imagery', 'roads']) { log(`${step}…`, { step }); look(); await wait(); } return { courseId: id }; },
  async exportCourse(id, on) { for (const frac of [0.1, 0.5, 0.9]) { on({ frac, msg: `Exporting ${frac}` }); look(); await wait(); } },
});
addToQueue({ kind: 'update', name: 'A course', courseId: 'a' });
look();
for (let i = 0; i < 100 && queueState().items[0].state !== 'done'; i++) await wait(5);
look();
const whole = seen.map((s) => s.whole);
assert.ok(whole.every((v, i) => !i || v >= whole[i - 1]), `it never goes back: ${whole}`);
assert.ok(seen.filter((s) => s.stage === 'build').every((s) => s.whole <= 0.61) && seen.filter((s) => s.stage === 'export').every((s) => s.whole >= 0.6));
assert.equal(whole.at(-1), 1);
ok('one bar covers the build and getting it ready for the game');

// a step that says nothing for a while: on it creeps, never far, and never back when the next thing is said
const slow = { id: 'slow', kind: 'update', stage: 'build', state: 'run', frac: 0.5 }, over = [0, 5, 15, 40, 120, 600].map((s) => shownOf(slow, 1e6 + s * 1000));
assert.ok(over.every((v, i) => !i || v > over[i - 1]) && over[0] === 0.3 && over.at(-1) < 0.39, `${over}`);
slow.frac = 0.55;
assert.ok(shownOf(slow, 1e6 + 601e3) >= over.at(-1));
slow.frac = 0;
assert.equal(shownOf(slow, 1e6 + 602e3), 0, 'begun again: from nothing');
ok('a long step keeps the bar moving a little');

// only got ready for the game: the bar is that alone
addToQueue({ kind: 'export', name: 'B', courseId: 'b' });
await wait(1);
assert.ok(queueState().items.at(-1).whole < 0.6);
for (let i = 0; i < 100 && queueState().items.at(-1).state !== 'done'; i++) await wait(5);
ok('an export alone starts from nothing');

// Claude wanted to look at it once it's built: kept with the build to the end, and only when it was asked for
addToQueue({ kind: 'build', name: 'C', args: { osmId: 7 }, survey: true });
addToQueue({ kind: 'build', name: 'D', args: { osmId: 8 }, survey: 'yes' });
for (let i = 0; i < 200 && queueState().items.some((x) => x.state === 'waiting' || x.state === 'run'); i++) await wait(5);
assert.deepEqual(queueState().items.slice(-2).map((x) => [x.name, x.state, x.survey]), [['C', 'done', true], ['D', 'done', undefined]]);
ok('a build remembers that Claude was wanted');

// each course once among the finished ones, as it last ended; other courses, and what Claude was wanted for, kept
const settled = async () => { for (let i = 0; i < 200 && queueState().items.some((x) => x.state === 'waiting' || x.state === 'run'); i++) await wait(5); };
const again = addToQueue({ kind: 'export', name: 'C', courseId: 'built7' }).item.id;
assert.equal(queueState().items.filter((x) => x.courseId === 'built7').length, 2, 'the one before stays while the new one is going');
await settled();
assert.deepEqual(queueState().items.filter((x) => x.courseId === 'built7').map((x) => [x.id, x.state, x.survey]), [[again, 'done', true]]);
assert.deepEqual(queueState().items.map((x) => x.courseId).sort(), ['a', 'b', 'built7', 'built8']);
// (a list kept from before, with the same one in it twice; builds that failed, of two courses at one club)
const old = (id, o) => ({ id, kind: 'export', name: 'S', courseId: 's', stage: 'export', state: 'done', msg: '', frac: 1, log: [], added: 1, started: 1, ended: 2, ...o });
const club = (id, group, ended) => old(id, { kind: 'build', stage: 'build', state: 'failed', name: 'Club', courseId: null, args: { osmId: 9, group }, ended });
fs.writeFileSync(path.join(dir, 'old.json'), JSON.stringify({ items: [old('s1', { ended: 9 }), old('s2', { ended: 5 }), club('n1', 'North', 3), club('s3', 'South', 3), club('n2', 'North', 4)] }));
initQueue(path.join(dir, 'old.json'), { exportBusy: () => false, cancelExport() {} });
assert.deepEqual(queueState().items.map((x) => x.id), ['s1', 's3', 'n2']);
ok('a finished course is listed once');
await wait(600);   // (its file is written half a second later)
fs.rmSync(dir, { recursive: true, force: true });
