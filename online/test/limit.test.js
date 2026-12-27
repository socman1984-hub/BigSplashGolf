import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { start, opening, player } from './helper.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

// (more than twice each limit, in case a minute ends half way)
test('too many new accounts from one address are refused, not from another', async () => {
  const from = async ip => (await s.call('POST', '/v1/account', { ip, body: opening() })).status;
  const got = [];
  for (let i = 0; i < 12; i++) got.push(await from('192.0.2.1'));
  assert.deepEqual(got.slice(0, 2), [201, 201]);
  assert.ok(got.includes(429), got.join());
  assert.equal(await from('192.0.2.2'), 201);
});

test('guessing at codes is slowed down', async () => {
  const got = [];
  for (let i = 0; i < 250; i++) got.push((await s.call('GET', '/v1/account', { code: '0'.repeat(64), ip: '192.0.2.3' })).status);
  assert.equal(got[0], 401);
  assert.ok(got.includes(429));
});

test('a full database takes no new accounts or items, and still deletes', async () => {
  // (the same server, but for how much room it thinks there is: less than an empty database takes)
  const at = new URL('../.wrangler/', import.meta.url), config = readFileSync(new URL('../wrangler.jsonc', import.meta.url), 'utf8');
  mkdirSync(at, { recursive: true });
  writeFileSync(new URL('no-room.jsonc', at), config.replace('"src/worker.js"', '"../src/worker.js"').replace('"migrations"', '"../migrations"').replace('"routes"', '"vars": { "ROOM": 1 },\n  "routes"'));
  const small = await start('./.wrangler/no-room.jsonc');
  try {
    const open = opening(), no = await small.call('POST', '/v1/account', { body: open });
    assert.deepEqual([no.status, no.body.error], [503, 'no-room']);
    const { hashToken } = await import('../src/code.js');
    await small.db.prepare("INSERT INTO accounts (id, token_hash, box, created) VALUES ('a', ?, ?, 1)").bind(await hashToken(open.token), open.box).run();
    const add = await small.push(open.token, player('sam', 'x'));
    assert.deepEqual([add.status, add.body.error], [503, 'no-room']);
    assert.equal((await small.push(open.token, { kind: 'player', key: 'sam', changed: 2, deleted: true })).status, 200);
    assert.equal((await small.changes(open.token)).status, 200);
    assert.equal((await small.call('DELETE', '/v1/account', { code: open.token })).status, 200);
  } finally { await small.stop(); }
});
