import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { start, round, roundKey, scrambled, b64, lock, unlock } from './helper.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

const K = scrambled('way/1');
const course = (key, data, changed = 1000) => ({ kind: 'course', key, changed, data: b64(lock(data)) });

test('a course comes back byte for byte', async () => {
  const { code } = await s.join();
  const bytes = randomBytes(150_000);
  assert.equal((await s.push(code, course(K, bytes))).body.items[0].saved, true);
  assert.ok(unlock((await s.changes(code)).body.items[0].data).equals(bytes));
  assert.equal((await s.push(code, course(K, 'new', 2000))).body.items[0].saved, true);
});

test('a course that could be read, by its name or its number on the map, is refused', async () => {
  const { code } = await s.join();
  const no = async it => assert.equal((await s.push(code, it)).status, 400, JSON.stringify(it).slice(0, 200));
  for (const key of ['way/326388023', 'Majestic Springs', K.toUpperCase(), K + '0']) await no(course(key, 'x'));
  await no({ ...course(K, 'x'), data: b64('{"format":"OpenTeeGolf course"}') });
  const r = round('r', 'x');
  for (const key of ['20261206-170658_Majestic_Springs_Golf_Club.otground', `${r.key}.otground`, K]) { await no({ ...r, key }); await no({ kind: 'round', key, changed: 1, deleted: true }); }
  for (const c of ['Majestic_Springs_Golf_Club', '', 'way/1']) await no({ ...r, result: { ...r.result, course: c } });
});

test('a name sent anyway is kept nowhere', async () => {
  const { code } = await s.join();
  const r = round('r', 'x');
  await s.push(code, { ...course(K, 'x'), name: 'Majestic Springs' }, { ...r, name: 'Majestic Springs', result: { ...r.result, courseName: 'Majestic Springs' } });
  for (const t of ['items', 'round_results']) {
    const { results } = await s.db.prepare(`SELECT * FROM ${t}`).all();
    assert.ok(results.length && !JSON.stringify(results).includes('Majestic'), t);
  }
});

test('the game is told what can be sent, and how things are kept', async () => {
  const { code } = await s.join();
  for (const _ of [0, 1]) {
    const { body } = await s.changes(code);
    assert.ok(body.kinds.includes('course')); assert.equal(body.format, 2);
    await s.push(code, course(K, 'x'));
  }
  assert.ok(roundKey('x').startsWith('20261206-220152-'));
});
