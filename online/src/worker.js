// Big Splash Golf's online backup: a player who turns it on has their players, bags, rounds, range
// games and courses kept here, and on every PC they enter their sync code on. How the game should use it: README.md.
//
//   POST   /v1/account         a new account { token, box }       -> { account }
//   GET    /v1/account         is this the right token, its box, and how much is kept
//   DELETE /v1/account         everything of theirs, gone
//   POST   /v1/account/code    a new code's { token, box }; the old one stops working
//   POST   /v1/push            save or delete up to 10 items
//   GET    /v1/changes?since=N what changed after N, oldest first
//
// All but the first want the token: "Authorization: Bearer <token>". Players, rounds, range games and
// courses come locked, and can't be read here: code.js, README.md.

import { readToken, hashToken } from './code.js';
import { FORMAT, KINDS, LIMITS, Refused, readPush, readOpening } from './check.js';

const PAGE_ITEMS = 50, PAGE_BYTES = 500_000;   // (the most in one answer to /changes)

export default {
  async fetch(request, env) {
    const site = siteReading(request);
    if (site && request.method === 'OPTIONS') return new Response(null, { status: 204, headers: site });
    let r;
    try {
      r = await route(request, env);
    } catch (e) {
      if (e instanceof Refused) r = answer(e.status, { error: e.error, message: e.message });
      else {
        console.error(e);
        r = answer(500, { error: 'server', message: 'Something went wrong on the server' });
      }
    }
    for (const [k, v] of Object.entries(site ?? {})) r.headers.set(k, v);
    return r;
  },
};

// The website's My golf page (docs/my-golf.html) may read a backup from a browser: these two calls, from the
// site and nowhere else (or, when this server runs on a PC for a test, from that PC). Nothing a browser sends
// from any page can save, change or delete. null: not that
const SITE = 'https://bigsplashgolf.com', READS = ['/v1/account', '/v1/changes'];
function siteReading(request) {
  const url = new URL(request.url), from = request.headers.get('origin') ?? '';
  const testing = ['localhost', '127.0.0.1'].includes(url.hostname) && /^http:\/\/(localhost|127\.0\.0\.1):\d+$/.test(from);
  const reads = request.method === 'GET' || (request.method === 'OPTIONS' && request.headers.get('access-control-request-method') === 'GET');
  if (!reads || !READS.includes(url.pathname) || !(from === SITE || testing)) return null;
  return { 'access-control-allow-origin': from, 'access-control-allow-headers': 'authorization', 'access-control-allow-methods': 'GET', 'access-control-max-age': '86400', vary: 'Origin' };
}

const ROUTES = {
  '/v1/account': { POST: createAccount, GET: withAccount(showAccount), DELETE: withAccount(deleteAccount) },
  '/v1/account/code': { POST: withAccount(changeCode) },
  '/v1/push': { POST: withAccount(push) },
  '/v1/changes': { GET: withAccount(changes) },
};

async function route(request, env) {
  const url = new URL(request.url);
  // (a code must never travel unencrypted; this PC talking to itself is fine)
  if (url.protocol !== 'https:' && !['localhost', '127.0.0.1'].includes(url.hostname)) throw new Refused(403, 'https-only', 'Use https');
  if (url.pathname === '/v1/health' && request.method === 'GET') return answer(200, { ok: true });
  const methods = Object.hasOwn(ROUTES, url.pathname) ? ROUTES[url.pathname] : null;
  if (!methods) throw new Refused(404, 'not-found', 'No such page');
  if (!Object.hasOwn(methods, request.method)) throw new Refused(405, 'method', 'Not that way');
  await limit(env.CALL_LIMIT, request);
  return methods[request.method](request, env, url);
}

function answer(status, body) {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store', 'x-content-type-options': 'nosniff' },
  });
}

async function limit(limiter, request) {
  const { success } = await limiter.limit({ key: request.headers.get('cf-connecting-ip') ?? 'local' });
  if (!success) throw new Refused(429, 'slow-down', 'Too many requests: try again in a minute');
}

// ---- accounts

function withAccount(handler) {
  return async (request, env, url) => {
    const m = /^Bearer\s+(.+)$/i.exec(request.headers.get('authorization') ?? '');
    const token = m && readToken(m[1]);
    const account = token && await env.DB.prepare('SELECT id, created, rev, box FROM accounts WHERE token_hash = ?').bind(await hashToken(token)).first();
    if (!account) throw new Refused(401, 'wrong-code', "That sync code isn't right");
    return handler(request, env, url, account);
  };
}

async function createAccount(request, env) {
  await limit(env.NEW_LIMIT, request);
  const { token, box } = readOpening(await readBody(request));
  roomFor((await env.DB.prepare('SELECT 1').run()).meta, LIMITS.newRoom, env);
  const id = crypto.randomUUID();
  await env.DB.prepare('INSERT INTO accounts (id, token_hash, box, created) VALUES (?, ?, ?, ?)').bind(id, await hashToken(token), box, Date.now()).run();
  return answer(201, { account: id });
}

// (every answer from the database says how big it is. env.ROOM: a test's own, for both)
function roomFor(meta, most, env) {
  if (meta.size_after > (env.ROOM ?? most)) throw new Refused(503, 'no-room', 'The online backup is out of room for now');
}

const usage = (env, id) => env.DB.prepare('SELECT COUNT(*) AS items, COALESCE(SUM(size), 0) AS bytes FROM items WHERE account = ?').bind(id);

async function showAccount(request, env, url, account) {
  const kept = await usage(env, account.id).first();
  return answer(200, { account: account.id, created: account.created, rev: account.rev, box: account.box, ...kept });
}

async function deleteAccount(request, env, url, account) {
  await env.DB.batch(['round_results', 'items'].map(t => env.DB.prepare(`DELETE FROM ${t} WHERE account = ?`).bind(account.id))
    .concat(env.DB.prepare('DELETE FROM accounts WHERE id = ?').bind(account.id)));
  return answer(200, { deleted: true });
}

async function changeCode(request, env, url, account) {
  const { token, box } = readOpening(await readBody(request));
  await env.DB.prepare('UPDATE accounts SET token_hash = ?, box = ? WHERE id = ?').bind(await hashToken(token), box, account.id).run();
  return answer(200, { changed: true });
}

// ---- saving

async function readBody(request) {
  const tooBig = () => new Refused(413, 'too-big', 'Too much at once');
  if (Number(request.headers.get('content-length')) > LIMITS.body) throw tooBig();
  // (counted as it comes: the length sent may be missing)
  const parts = [];
  let size = 0;
  for await (const part of request.body ?? []) {
    size += part.length;
    if (size > LIMITS.body) throw tooBig();
    parts.push(part);
  }
  try { return JSON.parse(await new Blob(parts).text()); } catch { throw new Refused(400, 'bad-request', "That isn't JSON"); }
}

const RESULT_COLUMNS = ['seat', 'player', 'course', 'started', 'tee', 'format', 'holes', 'strokes', 'par', 'handicap', 'finished', 'gimmes', 'auto_putt', 'boost'];

// The newer change to an item wins; the same thing sent again changes nothing. All of a push goes in, or
// (the database failing) none of it
async function push(request, env, url, account) {
  const items = readPush(await readBody(request), Date.now());
  const { results: [kept], meta } = await usage(env, account.id).run();
  // (deleting is always allowed)
  const adding = items.filter(it => !it.deleted);
  if (adding.length && (kept.items + adding.length > LIMITS.items || kept.bytes + adding.reduce((n, it) => n + it.data.length, 0) > LIMITS.bytes))
    throw new Refused(413, 'full', 'The online backup is full');
  if (adding.length) roomFor(meta, LIMITS.room, env);

  const db = env.DB, n = items.length;
  // (the i-th item's number: the account's count has just gone up by n)
  const REV = `(SELECT rev FROM accounts WHERE id = ?1) - ${n} + ?2`;
  const todo = [db.prepare('UPDATE accounts SET rev = rev + ? WHERE id = ? RETURNING rev').bind(n, account.id)];
  const saves = [];
  items.forEach((it, i) => {
    saves.push(todo.length);
    todo.push(db.prepare(`INSERT INTO items (account, kind, key, rev, changed, deleted, size, data)
      SELECT ?1, ?3, ?4, rev - ${n} + ?2, ?5, ?6, ?7, ?8 FROM accounts WHERE id = ?1
      ON CONFLICT (account, kind, key) DO UPDATE SET rev = excluded.rev, changed = excluded.changed, deleted = excluded.deleted, size = excluded.size, data = excluded.data
      WHERE excluded.changed >= items.changed AND (excluded.deleted <> items.deleted OR excluded.data IS NOT items.data)
      RETURNING rev`).bind(account.id, i + 1, it.kind, it.key, it.changed, it.deleted ? 1 : 0, it.data?.length ?? 0, it.data));
    if (it.kind !== 'round') return;
    // (its results follow it, only if it was saved just now: it then has this push's number)
    const saved = `EXISTS (SELECT 1 FROM items WHERE account = ?1 AND kind = 'round' AND key = ?3 AND rev = ${REV})`;
    todo.push(db.prepare(`DELETE FROM round_results WHERE account = ?1 AND round = ?3 AND ${saved}`).bind(account.id, i + 1, it.key));
    if (it.results.length) todo.push(db.prepare(`INSERT INTO round_results (account, round, ${RESULT_COLUMNS.join(', ')})
      SELECT ?1, ?3, ${RESULT_COLUMNS.map(c => `value ->> '${c}'`).join(', ')} FROM json_each(?4) WHERE ${saved}`).bind(account.id, i + 1, it.key, JSON.stringify(it.results)));
  });
  const done = await db.batch(todo);
  const rev = done[0].results[0]?.rev;
  if (rev === undefined) throw new Refused(401, 'wrong-code', "That sync code isn't right");   // (deleted meanwhile)
  return answer(200, {
    from: rev - n, rev,
    items: items.map((it, i) => ({ kind: it.kind, key: it.key, saved: done[saves[i]].results.length > 0 })),
  });
}

// ---- reading

function base64(data) {
  const b = new Uint8Array(data);
  let s = '';
  for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192));
  return btoa(s);
}

async function changes(request, env, url, account) {
  const text = url.searchParams.get('since') ?? '0';
  if (!/^\d{1,15}$/.test(text)) throw new Refused(400, 'bad-request', "since isn't right");
  // (more than the account has had: the database was put back to an earlier day. Start over)
  const since = Number(text) > account.rev ? 0 : Number(text);
  // (sizes first, so an answer stays small however big the items: at least one, then while they fit)
  const { results: next } = await env.DB.prepare('SELECT rev, size FROM items WHERE account = ? AND rev > ? ORDER BY rev LIMIT ?').bind(account.id, since, PAGE_ITEMS + 1).all();
  let take = 0, size = 0;
  while (take < Math.min(next.length, PAGE_ITEMS) && (take === 0 || size + next[take].size <= PAGE_BYTES)) size += next[take++].size;
  if (!take) return answer(200, { items: [], next: account.rev, more: false, kinds: KINDS, format: FORMAT });
  const last = next[take - 1].rev;
  const { results: rows } = await env.DB.prepare('SELECT kind, key, rev, changed, deleted, data FROM items WHERE account = ? AND rev > ? AND rev <= ? ORDER BY rev').bind(account.id, since, last).all();
  return answer(200, {
    items: rows.map(r => ({ kind: r.kind, key: r.key, rev: r.rev, changed: r.changed, ...(r.deleted ? { deleted: true } : { data: base64(r.data) }) })),
    next: last,
    more: take < next.length,
    format: FORMAT,
    kinds: KINDS,   // (what can be sent here: a game newer than the server keeps the rest to itself)
  });
}
