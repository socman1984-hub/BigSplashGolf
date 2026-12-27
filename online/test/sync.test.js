import test, { before, after } from 'node:test';
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { start, player, round, roundKey, scrambled, b64, lock, unlock } from './helper.js';
import { LIMITS } from '../src/check.js';

let s;
before(async () => { s = await start(); });
after(() => s.stop());

const text = it => unlock(it.data).toString();

test('what one PC saves, another gets back byte for byte', async () => {
  const { code } = await s.join();
  const bytes = randomBytes(60_000), key = '20261206-220152_\uc81c\uc8fc_\u30b4\u30eb\u30d5.otground';
  const r = await s.push(code, player('sam', 'Sam'), round(key, bytes));
  assert.equal(r.status, 200, JSON.stringify(r.body));
  assert.deepEqual([r.body.from, r.body.rev, r.body.items.map(i => i.saved)], [0, 2, [true, true]]);
  const { body } = await s.changes(code);
  assert.deepEqual(body.items.map(i => [i.kind, i.key, i.rev]), [['player', 'sam', 1], ['round', roundKey(key), 2]]);
  assert.ok(unlock(body.items[1].data).equals(bytes));
  assert.deepEqual([body.next, body.more], [2, false]);
  assert.equal((await s.changes(code, 2)).body.items.length, 0);
});

test('the newer change wins, whichever arrives last', async () => {
  const { code } = await s.join();
  await s.push(code, player('p', 'first', 1000));
  assert.equal((await s.push(code, player('p', 'newer', 3000))).body.items[0].saved, true);
  assert.equal((await s.push(code, player('p', 'older', 2000))).body.items[0].saved, false);
  const got = (await s.changes(code)).body.items;
  assert.equal(got.length, 1);
  assert.equal(text(got[0]), 'newer');
});

test('sending the same again is not a change', async () => {
  const { code } = await s.join();
  const { body: { rev } } = await s.push(code, round('r', 'round'));
  assert.equal((await s.push(code, round('r', 'round', 5000))).body.items[0].saved, false);
  assert.equal((await s.changes(code, rev)).body.items.length, 0);
});

test('a deleted round reaches the other PC, and its old copy there can\'t bring it back', async () => {
  const { code } = await s.join();
  const { body: { rev } } = await s.push(code, round('r', 'round', 1000));
  await s.push(code, { kind: 'round', key: roundKey('r'), changed: 2000, deleted: true });
  const got = (await s.changes(code, rev)).body.items;
  assert.deepEqual([got.length, got[0].deleted, 'data' in got[0]], [1, true, false]);
  assert.equal((await s.push(code, round('r', 'round', 1000))).body.items[0].saved, false);
  assert.equal((await s.call('GET', '/v1/account', { code })).body.bytes, 0);
});

test('a clock running ahead can\'t win for ever', async () => {
  const { code } = await s.join();
  await s.push(code, player('p', 'from 2090', Date.UTC(2090, 0)));
  const got = (await s.changes(code)).body.items[0];
  assert.ok(got.changed <= Date.now());
  assert.equal((await s.push(code, player('p', 'today', Date.now() + 1000))).body.items[0].saved, true);
});

test('round results follow their round: saved, corrected, left alone, deleted', async () => {
  const { account, code } = await s.join();
  const rows = async () => (await s.db.prepare('SELECT * FROM round_results WHERE account = ? ORDER BY seat').bind(account).all()).results;
  await s.push(code, player('x', 'x'), round('r', 'one', 1000, 80));
  const [r] = await rows();
  assert.deepEqual([r.player, r.course, r.strokes, r.par, r.handicap, r.auto_putt, r.gimmes, r.finished], ['sam-id', scrambled('majestic'), 80, 72, 8.5, 1, 0, 1]);
  await s.push(code, round('r', 'two', 3000, 75));
  assert.deepEqual((await rows()).map(x => x.strokes), [75, 90]);
  await s.push(code, round('r', 'late', 2000, 60));
  assert.deepEqual((await rows()).map(x => x.strokes), [75, 90]);
  await s.push(code, { kind: 'round', key: roundKey('r'), changed: 4000, deleted: true });
  assert.equal((await rows()).length, 0);
});

test('a long history comes in pages: nothing missed, nothing twice', async () => {
  const { code } = await s.join();
  const total = 120;
  for (let i = 0; i < total; i += 10) await s.push(code, ...Array.from({ length: 10 }, (_, k) => round(`r${i + k}`, randomBytes(15_000))));
  const seen = [];
  let since = 0, pages = 0, more = true;
  while (more) {
    const { body } = await s.changes(code, since);
    assert.ok(body.items.length > 0 && body.items.reduce((n, i) => n + i.data.length, 0) < 700_000);
    seen.push(...body.items.map(i => i.key));
    since = body.next; more = body.more; pages++;
  }
  assert.deepEqual(seen, Array.from({ length: total }, (_, i) => roundKey(`r${i}`)));
  assert.ok(pages > 1);
});

test('two PCs saving at the same moment lose nothing', async () => {
  const { code } = await s.join();
  const all = await Promise.all(Array.from({ length: 12 }, (_, i) => s.push(code, player(`a${i}`, `a${i}`), player(`b${i}`, `b${i}`), player('shared', `v${i}`, 1000 + i))));
  assert.ok(all.every(r => r.status === 200));
  const { body } = await s.changes(code);
  assert.equal(body.items.length, 25);
  assert.equal(new Set(body.items.map(i => i.rev)).size, 25);
  assert.equal(text(body.items.find(i => i.key === 'shared')), 'v11');
});

test('a PC ahead of the server (its database put back) starts over', async () => {
  const { code } = await s.join();
  await s.push(code, player('p', 'Sam'));
  assert.equal((await s.changes(code, 500)).body.items.length, 1);
});

test('bad pushes are refused whole', async () => {
  const { code } = await s.join();
  const ok = player('ok', 'ok');
  const noResult = { ...round('r', 'x') }; delete noResult.result;
  const wrong = [
    [], [{ ...ok, kind: 'club' }], [{ ...ok, key: '' }], [{ ...ok, key: 'a\nb' }], [{ ...ok, changed: '5' }], [{ ...ok, changed: -1 }],
    [{ ...ok, data: '***' }], [{ ...ok, data: undefined }], [ok, ok], [noResult], [null],
    [{ ...round('r', 'x'), result: { ...round('r', 'x').result, players: [{ id: 'a' }] } }],
    Array.from({ length: 11 }, (_, i) => player(`${i}`, 'x')),
  ];
  assert.equal((await s.push(code, ok)).status, 200);
  const rev = (await s.changes(code)).body.next;
  for (const items of wrong) {
    const r = await s.push(code, ...items);
    assert.equal(r.status, 400, JSON.stringify(items)?.slice(0, 200));
  }
  // (a good item beside a bad one isn't saved either)
  assert.equal((await s.push(code, player('beside', 'x'), { ...ok, kind: 'nope' })).status, 400);
  assert.equal((await s.changes(code, rev)).body.items.length, 0);
  for (const raw of ['', '{', '[]', 'null']) assert.equal((await s.call('POST', '/v1/push', { code, raw: raw || undefined })).status, 400);
  assert.equal((await s.call('GET', '/v1/changes?since=-1', { code })).status, 400);
});

test('too big, or too much in all, is refused; deleting still works', async () => {
  const { account, code } = await s.join();
  const big = { kind: 'player', key: 'big', changed: 1, data: b64(Buffer.alloc(LIMITS.item, 1)) };
  assert.equal((await s.push(code, big)).status, 200);
  assert.equal(Buffer.from((await s.changes(code)).body.items[0].data, 'base64').length, LIMITS.item);
  assert.equal((await s.push(code, { ...big, key: 'more', data: b64(Buffer.alloc(LIMITS.item + 1, 1)) })).status, 413);
  assert.equal((await s.call('POST', '/v1/push', { code, raw: 'x'.repeat(LIMITS.body + 1) })).status, 413);
  await s.db.prepare('UPDATE items SET size = ? WHERE account = ?').bind(LIMITS.bytes, account).run();
  const full = await s.push(code, player('one more', 'x'));
  assert.deepEqual([full.status, full.body.error], [413, 'full']);
  assert.equal((await s.push(code, { kind: 'player', key: 'big', changed: 2, deleted: true })).status, 200);
  assert.equal((await s.push(code, player('one more', 'x'))).status, 200);
});
