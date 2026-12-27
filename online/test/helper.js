// The Worker as wrangler.jsonc and the migrations have it, in Cloudflare's own local runtime with a
// database of its own: nothing goes online.
import { createHash, randomBytes } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { createTestHarness } from 'wrangler';

export async function start(configPath = './wrangler.jsonc') {
  const server = createTestHarness({ root: fileURLToPath(new URL('..', import.meta.url)), workers: [{ configPath }] });
  await server.listen();
  const worker = server.getWorker();
  await worker.applyD1Migrations('DB');
  const { DB: db } = await worker.getEnv();
  // (each account at an address of its own, as the limits go by address)
  const ips = new Map();
  let lastIp = 0;
  const newIp = () => `198.51.${100 + (++lastIp >> 8)}.${lastIp & 255}`;
  const call = async (method, path, { code, body, raw, ip, origin = 'https://api.test' } = {}) => {
    const r = await worker.fetch(origin + path, {
      method,
      headers: { 'cf-connecting-ip': ip ?? ips.get(code) ?? newIp(), ...(code ? { authorization: `Bearer ${code}` } : {}) },
      body: raw ?? (body === undefined ? undefined : JSON.stringify(body)),
    });
    return { status: r.status, body: await r.json() };
  };
  const join = async () => {
    const ip = newIp(), open = opening(), { body } = await call('POST', '/v1/account', { ip, body: open });
    ips.set(open.token, ip);
    return { account: body.account, code: open.token, box: open.box };
  };
  const push = (code, ...items) => call('POST', '/v1/push', { code, body: { items } });
  const changes = (code, since = 0) => call('GET', `/v1/changes?since=${since}`, { code });
  return { db, fetch: (url, o) => worker.fetch(url, o), call, join, push, changes, stop: () => server.close() };
}

// (a new code's token and the account's locked key, as the game makes them)
export const opening = () => ({ token: randomBytes(32).toString('hex'), box: randomBytes(61).toString('base64') });
export const b64 = v => Buffer.from(v).toString('base64');
// (as locked by the game, so far as the server can tell)
export const lock = v => Buffer.concat([Buffer.from([1]), Buffer.alloc(28), Buffer.from(v)]);
export const unlock = data => Buffer.from(data, 'base64').subarray(29);
// (keys as the game scrambles them: any will do here)
export const scrambled = v => createHash('sha256').update(v).digest('hex').slice(0, 32);
export const roundKey = v => `20261206-220152-${scrambled(v)}`;
export const player = (key, data, changed = 1000) => ({ kind: 'player', key, changed, data: b64(lock(data)) });
export const round = (key, data, changed = 1000, strokes = 72) => ({
  kind: 'round', key: roundKey(key), changed, data: b64(lock(data)),
  result: {
    course: scrambled('majestic'), started: 1_766_000_000_000, format: 'stroke', finished: true, gimmes: false, autoPutt: true, boost: false,
    players: [{ id: 'sam-id', tee: 'White', holes: 18, strokes, par: 72, handicap: 8.5 }, { id: '', tee: 'Red', holes: 18, strokes: 90, par: 72, handicap: 0 }],
  },
});
