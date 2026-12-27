// The website's My golf page, but for what's drawn: its own files (docs/my-golf/) opening a backup from the real
// server in Cloudflare's local runtime. page_browser.js looks at the page itself.
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { readFile, readdir } from 'node:fs/promises';
import { randomBytes } from 'node:crypto';
import { start } from './helper.js';
import { madeUpAccount, ROUNDS, newCode } from './page_site.js';
import { lock, keyOf, tokenOf } from './lock.js';
import { tidy, passOf, readBackup, unlock, unzip } from '../../docs/my-golf/open.js';
import { decodeRound } from '../../docs/my-golf/round.js';
import { rowsOf, totals, clubsOf, indexOf, expected, clubName } from '../../docs/my-golf/numbers.js';

const SITE = 'https://bigsplashgolf.com', API = 'https://api.test';
let s, real, sent;
before(async () => {
  s = await start();
  real = globalThis.fetch;
  // (the page's own calls, as a browser on the site makes them, each one kept to look at)
  globalThis.fetch = async (url, o = {}) => {
    const u = String(url);
    if (!u.startsWith(API)) return real(url, o);
    sent.push([o.method ?? 'GET', u, JSON.stringify(o.headers ?? {}), String(o.body ?? '')]);
    return s.fetch(u, { method: o.method, body: o.body, headers: { ...o.headers, origin: SITE, 'cf-connecting-ip': '203.0.113.9' } });
  };
  sent = [];
});
after(async () => { globalThis.fetch = real; await s.stop(); });

const game = async () => Promise.all((await readdir(ROUNDS)).filter(f => f.endsWith('.otground')).map(async f => decodeRound(new Uint8Array(await readFile(ROUNDS + f)))));

test('a code is read as the game reads it, and makes the same token and key', async () => {
  assert.equal(tidy(' abcde-fghjk mnpqr–stvwx '), 'ABCDEFGHJKMNPQRSTVWX');
  assert.equal(tidy('oil00-00000-00000-00000'), '01100000000000000000');
  for (const bad of ['', 'ABCDE', 'ABCDE-FGHJK-MNPQR-STVW', 'ABCDE-FGHJK-MNPQR-STVW!', 'x'.repeat(21)]) assert.equal(tidy(bad), null);
  const code = newCode(), pass = await passOf(code);
  assert.equal(pass.token, tokenOf(code));
  assert.deepEqual(Buffer.from(pass.codeKey), keyOf(code));
});

test('the lock opens only with its key, as what it was locked as, unchanged', async () => {
  const k = randomBytes(32), key = await crypto.subtle.importKey('raw', k, 'AES-GCM', false, ['decrypt']), b = new Uint8Array(lock(k, 'round/a', Buffer.from('hello')));
  assert.equal(Buffer.from(await unlock(key, 'round/a', b)).toString(), 'hello');
  await assert.rejects(unlock(key, 'round/b', b));
  b[15] ^= 1;
  await assert.rejects(unlock(key, 'round/a', b));
});

test('a backup opens, with nothing sent but the token', async () => {
  const a = await madeUpAccount(API);
  sent = [];
  const got = await readBackup(API, await passOf(a.code));
  assert.equal(got.unread, 0);
  assert.equal(got.rounds.length, (await readdir(ROUNDS)).filter(f => f.endsWith('.otground')).length);
  assert.equal(got.players.length, 2);
  assert.equal(got.games[0].title, 'Long drive');
  assert.equal(got.bags.get('all')[0], 'DR');
  assert.equal(JSON.parse(Buffer.from(await unzip((await got.courses[0]()).subarray(4), 1e7)).toString()).name, 'Willow_Bend');
  assert.ok(got.rounds[0].name.endsWith('.otground'));
  assert.ok(sent.length >= 2);
  for (const [method, url, headers, body] of sent) {
    assert.equal(method, 'GET');
    assert.match(url, /^https:\/\/api\.test\/v1\/(account|changes\?since=\d+)$/);
    assert.deepEqual(JSON.parse(headers), { authorization: `Bearer ${a.token}` });
    assert.equal(body, '');
    for (const w of a.words) assert.ok(!(url + headers).includes(w));
  }
});

test('a wrong code, an empty backup, no answer and too many tries each say so', async () => {
  const kind = async (code) => readBackup(API, await passOf(code)).then(() => 'opened', e => e.kind);
  assert.equal(await kind(newCode()), 'code');
  const empty = await madeUpAccount(API, { rounds: false }), got = await readBackup(API, await passOf(empty.code));
  assert.deepEqual([got.rounds.length, got.players.length, got.unread], [0, 0, 0]);
  const was = globalThis.fetch, answer = (status, body) => { globalThis.fetch = async () => new Response(body, { status }); };
  try {
    globalThis.fetch = async () => { throw new TypeError('Failed to fetch'); };
    assert.equal(await kind(empty.code), 'offline');
    answer(429, '{"error":"slow-down"}'); assert.equal(await kind(empty.code), 'busy');
    answer(500, '{"error":"server"}'); assert.equal(await kind(empty.code), 'server');
    answer(200, '<html>a hotel’s sign-in</html>'); assert.equal(await kind(empty.code), 'offline');
    globalThis.fetch = async (u, o) => { const r = await was(u, o), j = await r.json(); return Response.json(u.includes('changes') ? { ...j, format: 3 } : j); };
    assert.equal(await kind(empty.code), 'format');
  } finally { globalThis.fetch = was; }
});

test('the server lets the site read, and nothing else', async () => {
  const go = async (method, path, origin, asks) => s.fetch(API + path, { method, headers: { origin, 'cf-connecting-ip': '203.0.113.10', ...(asks ? { 'access-control-request-method': asks, 'access-control-request-headers': 'authorization' } : {}) } });
  const allowed = async (...a) => (await go(...a)).headers.get('access-control-allow-origin');
  for (const path of ['/v1/account', '/v1/changes']) {
    assert.equal(await allowed('OPTIONS', path, SITE, 'GET'), SITE);
    assert.equal(await allowed('GET', path, SITE), SITE);   // (a 401: the page must be able to read why)
    for (const other of ['https://evil.example', 'http://bigsplashgolf.com', 'https://bigsplashgolf.com.evil.example', 'null', 'http://127.0.0.1:8792']) assert.equal(await allowed('GET', path, other), null);
    for (const m of ['POST', 'DELETE']) assert.equal(await allowed('OPTIONS', path, SITE, m), null);
  }
  for (const path of ['/v1/push', '/v1/account/code', '/v1/health']) assert.equal(await allowed('OPTIONS', path, SITE, 'POST'), null);
  assert.equal(await allowed('DELETE', '/v1/account', SITE), null);
  assert.equal((await go('OPTIONS', '/v1/account', SITE, 'GET')).headers.get('access-control-allow-methods'), 'GET');
});

// (shots.csv: the same rounds exported by the game itself, History > Export)
test('rounds the game made read here as they do there', async () => {
  const [head, ...lines] = (await readFile(ROUNDS + 'shots.csv', 'utf8')).replace('\ufeff', '').trim().split(/\r?\n/).map(l => l.split(','));
  const rounds = (await game()).sort((a, b) => b.start - a.start), LIES = ['', 'water', 'green', 'fringe', 'fairway', 'tee', 'first cut', 'rough', 'deep rough', 'native', 'path', 'bunker', 'out of bounds'];
  const mine = rounds.flatMap(R => R.shots.map(x => [R, x]));
  assert.equal(mine.length, lines.length);
  const near = (a, b, digits, what) => (b === '' ? assert.equal(a, null, what) : assert.ok(Math.abs(a - Number(b)) <= 0.51 * 10 ** -digits, `${what}: ${a} here, ${b} in the game`));
  lines.forEach((l, i) => {
    const g = Object.fromEntries(head.map((k, j) => [k, l[j]])), [R, x] = mine[i], at = `shot ${i + 1}`, sent = (bit, v) => (x.sent & bit ? v : null);
    assert.equal(R.course, g.course, at);
    assert.equal(R.players[x.player].name, g.player, at);
    assert.equal(String(R.holes[x.hole].number), g.hole, at);
    assert.equal(String(x.stroke), g.stroke, at);
    assert.equal(String(x.penalty), g['penalty strokes'], at);
    assert.equal(clubName(x.club), g.club, at);
    assert.equal(LIES[x.lie], g.lie.toLowerCase(), at);
    near(sent(1, x.ballSpeed), g['ball speed mph'], 1, at); near(sent(2, x.launch), g['launch deg'], 1, at); near(sent(8, x.totalSpin), g['total spin rpm'], 0, at);
    near(sent(256, x.clubSpeed), g['club speed mph'], 1, at); near(sent(1024, x.face), g['face deg'], 1, at); near(sent(2048, x.path), g['path deg'], 1, at);
    near(sent(4096, x.loft), g['loft deg'], 1, at); near(sent(8192, x.smash), g.smash, 2, at); near(sent(128, x.lmCarry), g['launch monitor carry yd'], 1, at);
    near(x.carry, g['carry m'], 1, at); near(x.total, g['total m'], 1, at); near(x.offline, g['offline m'], 1, at); near(x.apex, g['apex m'], 1, at);
    near(x.fromPin, g['from pin m'], 1, at); near(x.toPin, g['to pin m'], 1, at);
    // (its flight starts where it was hit and ends where it stopped)
    for (const [p, q] of [[x.points[0], x.start], [x.points.at(-1), x.rest]]) p.forEach((v, k) => assert.ok(Math.abs(v - q[k]) < 0.02, at));
  });
});

test('damaged rounds are refused, not guessed at', async () => {
  const f = (await readdir(ROUNDS)).find(x => x.endsWith('.otground')), b = new Uint8Array(await readFile(ROUNDS + f));
  await assert.rejects(decodeRound(b.slice(0, b.length >> 1)));
  await assert.rejects(decodeRound(new Uint8Array(20)));
  await assert.rejects(decodeRound(new Uint8Array()));
  await assert.rejects(unzip(b.subarray(8), 1000), /too big/);
});

test('the numbers add up', async () => {
  const rounds = await game(), rows = rowsOf(rounds, 'test-alex'), T = totals(rows);
  assert.ok(rows.length >= 3);
  assert.ok(rows.every((r, i) => !i || r.R.start >= rows[i - 1].R.start));
  assert.equal(T.holes, T.mix.reduce((a, b) => a + b));
  assert.ok(T.fairways + T.missLeft + T.missRight === T.fairwayChances && T.gir + T.scrambleChances === T.girChances);
  for (const { R, p, st } of rows) if (R.holes.every(H => !H.scores[p].picked)) assert.equal(st.strokes, R.shots.filter(x => x.player === p).reduce((n, x) => n + 1 + x.penalty, 0));
  assert.ok(clubsOf(rows).every(c => c.carry > 20 && c.total >= c.carry - 1));
  // (otg::history::Index, by hand)
  assert.equal(indexOf([10, 12]), null);
  assert.equal(indexOf([12, 10, 14]), 8);
  assert.equal(indexOf([9, 8, 7, 6, 5, 4]), 3.5);
  assert.equal(indexOf(Array.from({ length: 30 }, (_, i) => i)), 3.5);
  assert.ok(Math.abs(expected(2, 8 / 3.28084) - 1.5) < 1e-6 && Math.abs(expected(4, 100 / 1.09361) - 2.8) < 1e-6);
});
