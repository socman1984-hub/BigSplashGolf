import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { start, player, round } from './helper.js';
import { newCode, tidyCode } from '../src/code.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

test('codes are forgiving to type, and different every time', () => {
  const c = newCode();
  assert.match(c, /^[0-9A-HJKMNP-TV-Z]{5}(-[0-9A-HJKMNP-TV-Z]{5}){3}$/);
  assert.equal(tidyCode(` ${c.toLowerCase().replaceAll('-', ' ')} `), c.replaceAll('-', ''));
  assert.equal(tidyCode('OIL00-00000-00000-00000'), '01100000000000000000');
  for (const no of ['', 'short', c + 'A', 'U'.repeat(20), '\u00e9'.repeat(20)]) assert.equal(tidyCode(no), null);
  assert.equal(new Set(Array.from({ length: 1000 }, newCode)).size, 1000);
});

test('a new account opens with its code, however typed, and no other', async () => {
  const { account, code } = await s.join();
  const r = await s.call('GET', '/v1/account', { code: code.toLowerCase() });
  assert.equal(r.status, 200);
  assert.equal(r.body.account, account);
  assert.deepEqual([r.body.items, r.body.bytes, r.body.rev], [0, 0, 0]);
  assert.equal((await s.call('GET', '/v1/account', { code: newCode() })).status, 401);
  assert.equal((await s.call('GET', '/v1/account', { code: 'nonsense' })).status, 401);
  assert.equal((await s.call('GET', '/v1/account')).status, 401);
});

test('the code itself is never stored', async () => {
  const { code } = await s.join();
  const all = JSON.stringify((await s.db.prepare('SELECT * FROM accounts').all()).results);
  assert.ok(!all.includes(code) && !all.includes(tidyCode(code)));
});

test('a new code replaces the old one and keeps the rounds', async () => {
  const { code } = await s.join();
  await s.push(code, player('a', 'Sam'));
  const { body } = await s.call('POST', '/v1/account/code', { code });
  assert.equal((await s.changes(code)).status, 401);
  assert.equal((await s.changes(body.code)).body.items.length, 1);
});

test('one account never sees or touches another', async () => {
  const a = await s.join(), b = await s.join();
  await s.push(a.code, player('same', 'mine'), round('r', 'my round'));
  assert.equal((await s.changes(b.code)).body.items.length, 0);
  await s.push(b.code, { kind: 'player', key: 'same', changed: 9e12, deleted: true }, { kind: 'round', key: 'r', changed: 9e12, deleted: true });
  const got = (await s.changes(a.code)).body.items;
  assert.deepEqual(got.map(i => !!i.deleted), [false, false]);
  assert.equal((await s.db.prepare('SELECT COUNT(*) AS n FROM round_results WHERE account = ?').bind(a.account).first()).n, 2);
});

test('deleting an account leaves nothing of it, and others alone', async () => {
  const a = await s.join(), b = await s.join();
  for (const x of [a, b]) await s.push(x.code, player('p', 'Sam'), round('r', 'round'));
  assert.equal((await s.call('DELETE', '/v1/account', { code: a.code })).status, 200);
  assert.equal((await s.changes(a.code)).status, 401);
  for (const [t, col] of [['accounts', 'id'], ['items', 'account'], ['round_results', 'account']]) {
    const n = async id => (await s.db.prepare(`SELECT COUNT(*) AS n FROM ${t} WHERE ${col} = ?`).bind(id).first()).n;
    assert.equal(await n(a.account), 0, t);
    assert.ok(await n(b.account) > 0, t);
  }
});

test('unencrypted, unknown and wrong requests are turned away', async () => {
  const { code } = await s.join();
  assert.equal((await s.call('GET', '/v1/account', { code, origin: 'http://api.test' })).status, 403);
  assert.equal((await s.call('GET', '/v1/health')).status, 200);
  assert.equal((await s.call('GET', '/nope')).status, 404);
  assert.equal((await s.call('GET', '/constructor')).status, 404);
  assert.equal((await s.call('PUT', '/v1/push', { code })).status, 405);
});
