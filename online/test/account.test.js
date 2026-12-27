import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { start, player, round, roundKey, opening, b64 } from './helper.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

test('a new account opens with its token, and no other', async () => {
  const { account, code, box } = await s.join();
  const r = await s.call('GET', '/v1/account', { code });
  assert.equal(r.status, 200);
  assert.deepEqual([r.body.account, r.body.box], [account, box]);
  assert.deepEqual([r.body.items, r.body.bytes, r.body.rev], [0, 0, 0]);
  assert.equal((await s.call('GET', '/v1/account', { code: opening().token })).status, 401);
  assert.equal((await s.call('GET', '/v1/account', { code: 'nonsense' })).status, 401);
  assert.equal((await s.call('GET', '/v1/account')).status, 401);
  for (const body of [{}, { token: 'short', box: opening().box }, { token: opening().token }, { token: opening().token, box: '<>' }])
    assert.equal((await s.call('POST', '/v1/account', { body })).status, 400);
});

test('the token itself is never stored', async () => {
  const { code } = await s.join();
  assert.ok(!JSON.stringify((await s.db.prepare('SELECT * FROM accounts').all()).results).includes(code));
});

test('a new code replaces the old one and keeps the rounds', async () => {
  const { code } = await s.join(), next = opening();
  await s.push(code, player('a', 'Sam'));
  assert.equal((await s.call('POST', '/v1/account/code', { code, body: next })).status, 200);
  assert.equal((await s.changes(code)).status, 401);
  assert.equal((await s.changes(next.token)).body.items.length, 1);
  assert.equal((await s.call('GET', '/v1/account', { code: next.token })).body.box, next.box);
});

test('a player, round or range game that isn\'t locked is refused; a bag needn\'t be', async () => {
  const { code } = await s.join(), open = b64('{"id":"x","name":"Sam, with enough words after it"}');
  for (const it of [player('p', ''), round('r', ''), { kind: 'game', key: 'g', changed: 1 }]) assert.equal((await s.push(code, { ...it, data: open })).status, 400, it.kind);
  assert.equal((await s.push(code, { kind: 'bag', key: 'all', changed: 1, data: b64('DR,PT') })).status, 200);
});

test('one account never sees or touches another', async () => {
  const a = await s.join(), b = await s.join();
  await s.push(a.code, player('same', 'mine'), round('r', 'my round'));
  assert.equal((await s.changes(b.code)).body.items.length, 0);
  await s.push(b.code, { kind: 'player', key: 'same', changed: 9e12, deleted: true }, { kind: 'round', key: roundKey('r'), changed: 9e12, deleted: true });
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
