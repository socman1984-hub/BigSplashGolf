import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { start, opening } from './helper.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

// (more than twice each limit, in case a minute ends half way)
test('too many new accounts from one address are refused, not from another', async () => {
  const from = async ip => (await s.call('POST', '/v1/account', { ip, body: opening() })).status;
  const got = [];
  for (let i = 0; i < 12; i++) got.push(await from('192.0.2.1'));
  assert.deepEqual(got.slice(0, 5), [201, 201, 201, 201, 201]);
  assert.ok(got.includes(429), got.join());
  assert.equal(await from('192.0.2.2'), 201);
});

test('guessing at codes is slowed down', async () => {
  const got = [];
  for (let i = 0; i < 250; i++) got.push((await s.call('GET', '/v1/account', { code: '0'.repeat(64), ip: '192.0.2.3' })).status);
  assert.equal(got[0], 401);
  assert.ok(got.includes(429));
});
