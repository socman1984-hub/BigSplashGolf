import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { start, player, b64, lock, unlock } from './helper.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

const course = (key, data, changed = 1000, name = 'Majestic Springs Golf Club') => ({ kind: 'course', key, changed, name, data: b64(lock(data)) });
const row = (account, key) => s.db.prepare("SELECT name, deleted, size FROM items WHERE account = ? AND kind = 'course' AND key = ?").bind(account, key).first();

test('a course comes back byte for byte, its name kept readable', async () => {
  const { code, account } = await s.join();
  const bytes = randomBytes(150_000), name = 'Næstved Golfklub 제주';
  assert.equal((await s.push(code, course('way/1', bytes, 1000, name))).body.items[0].saved, true);
  const { body } = await s.changes(code);
  assert.ok(unlock(body.items[0].data).equals(bytes));
  assert.equal((await row(account, 'way/1')).name, name);
  assert.equal((await s.push(code, course('way/1', 'new', 2000, 'Renamed'))).body.items[0].saved, true);
  assert.equal((await row(account, 'way/1')).name, 'Renamed');
});

test('deleted: its name and data go', async () => {
  const { code, account } = await s.join();
  await s.push(code, course('way/1', 'x'));
  await s.push(code, { kind: 'course', key: 'way/1', changed: 2000, deleted: true });
  assert.deepEqual({ ...await row(account, 'way/1') }, { name: null, deleted: 1, size: 0 });
});

test('a course without a name, or not locked, is refused; other things keep no name', async () => {
  const { code, account } = await s.join();
  for (const name of [undefined, '', 7, 'x'.repeat(201)]) assert.equal((await s.push(code, { ...course('way/1', 'x'), name })).status, 400);
  assert.equal((await s.push(code, { ...course('way/1', 'x'), data: b64('{"format":"OpenTeeGolf course"}') })).status, 400);
  await s.push(code, { ...player('p', 'x'), name: 'Sam' });
  assert.equal((await s.db.prepare('SELECT name FROM items WHERE account = ?').bind(account).first()).name, null);
});

test('the game is told what can be sent, with changes or without', async () => {
  const { code } = await s.join();
  assert.ok((await s.changes(code)).body.kinds.includes('course'));
  await s.push(code, course('way/1', 'x'));
  assert.ok((await s.changes(code)).body.kinds.includes('course'));
});
