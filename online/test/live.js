// The live server, with two made-up accounts that are deleted again: node test/live.js. With "limits", it
// also asks too often, on purpose (nothing is saved by it): this address then waits a minute.
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { round, roundKey, scrambled } from './helper.js';
import { lock, unlock, keyOf, tokenOf } from './lock.js';

const LIVE = process.env.BACKUP_LIVE ?? 'https://api.bigsplashgolf.com';
async function call(method, path, { token, body, origin = LIVE } = {}) {
  const r = await fetch(origin + path, { method, redirect: 'manual', headers: token ? { authorization: `Bearer ${token}` } : {}, body: body && JSON.stringify(body) });
  const text = await r.text();
  let said; try { said = JSON.parse(text); } catch { said = text.slice(0, 200); }
  return { status: r.status, body: said };
}
const ok = what => console.log('PASS', what);

if (process.argv.includes('limits')) {
  // (a bad request counts, and makes no account)
  const made = await Promise.all(Array.from({ length: 30 }, () => call('POST', '/v1/account', { body: {} })));
  console.log('new accounts:', count(made)); assert.ok(made.some(r => r.status === 429)); ok('too many new accounts are refused');
  const got = [];
  for (let i = 0; i < 10; i++) got.push(...await Promise.all(Array.from({ length: 40 }, () => call('GET', '/v1/account', { token: '0'.repeat(64) }))));
  console.log('wrong tokens:', count(got)); assert.ok(got.some(r => r.status === 429)); ok('guessing is slowed down');
  process.exit(0);
}
function count(rs) { const n = {}; for (const r of rs) n[r.status] = (n[r.status] ?? 0) + 1; return JSON.stringify(n); }

const code = () => randomBytes(15).toString('hex').slice(0, 20).toUpperCase();
const mine = [];
async function join() {
  const c = code(), key = randomBytes(32), a = { token: tokenOf(c), key, code: c };
  const r = await call('POST', '/v1/account', { body: { token: a.token, box: lock(keyOf(c), 'key', key).toString('base64') } });
  assert.equal(r.status, 201, JSON.stringify(r.body)); mine.push(a);
  return a;
}
try {
  const a = await join(), b = await join(); ok('accounts made');
  const file = roundKey('Made up'), way = scrambled('way/1'), bytes = randomBytes(12_000), at = Date.now() - 1000;
  const items = [
    { kind: 'player', key: 'made-up', changed: at, data: lock(a.key, 'player/made-up', '{"name":"Madeupname"}').toString('base64') },
    { ...round('Made up', 'x', at), data: lock(a.key, `round/${file}`, bytes).toString('base64') },
  ];
  const t = Date.now(), pushed = await call('POST', '/v1/push', { token: a.token, body: { items } });
  assert.equal(pushed.status, 200, JSON.stringify(pushed.body)); assert.ok(pushed.body.items.every(i => i.saved)); ok(`saved in ${Date.now() - t} ms`);
  const box = (await call('GET', '/v1/account', { token: a.token })).body.box, key = unlock(keyOf(a.code), 'key', Buffer.from(box, 'base64'));
  const got = (await call('GET', '/v1/changes?since=0', { token: a.token })).body.items;
  assert.ok(unlock(key, `round/${file}`, Buffer.from(got[1].data, 'base64')).equals(bytes)); ok('read back byte for byte, with nothing but the code');
  assert.equal((await call('GET', '/v1/changes?since=0', { token: b.token })).body.items.length, 0); ok("another account sees none of it");
  assert.equal((await call('GET', '/v1/changes?since=0')).status, 401);
  assert.equal((await call('GET', '/v1/changes?since=0', { token: tokenOf(code()) })).status, 401); ok('no token or a wrong one: refused');
  assert.equal((await call('POST', '/v1/push', { token: a.token, body: { items: [{ ...items[0], data: Buffer.from('{"name":"Madeupname","more":"enough of it"}').toString('base64') }] } })).status, 400); ok('a name not encrypted: refused');
  const design = randomBytes(150_000), course = { kind: 'course', key: way, changed: at, data: lock(a.key, `course/${way}`, design).toString('base64') };
  assert.equal((await call('POST', '/v1/push', { token: a.token, body: { items: [course] } })).body.items?.[0].saved, true);
  const since = (await call('GET', `/v1/changes?since=${pushed.body.rev}`, { token: a.token })).body;
  assert.ok(since.kinds.includes('course') && unlock(key, `course/${way}`, Buffer.from(since.items[0].data, 'base64')).equals(design)); ok('a course: the same');
  assert.equal(since.format, 2);
  assert.equal((await call('POST', '/v1/push', { token: a.token, body: { items: [{ ...course, key: 'way/1' }] } })).status, 400); ok('a course that can be told: refused');
  const plain = await call('GET', '/v1/account', { token: a.token, origin: LIVE.replace('https:', 'http:') });
  assert.ok(plain.status !== 200, String(plain.status)); ok(`without https: refused (${plain.status})`);
} finally {
  for (const a of mine) { assert.equal((await call('DELETE', '/v1/account', { token: a.token })).status, 200); assert.equal((await call('GET', '/v1/account', { token: a.token })).status, 401); }
  ok('both accounts deleted');
}
