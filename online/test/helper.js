// The Worker as wrangler.jsonc and the migrations have it, in Cloudflare's own local runtime with a
// database of its own: nothing goes online.
import { fileURLToPath } from 'node:url';
import { createTestHarness } from 'wrangler';

export async function start() {
  const server = createTestHarness({ root: fileURLToPath(new URL('..', import.meta.url)), workers: [{ configPath: './wrangler.jsonc' }] });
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
    const ip = newIp(), { body } = await call('POST', '/v1/account', { ip });
    ips.set(body.code, ip);
    return body;
  };
  const push = (code, ...items) => call('POST', '/v1/push', { code, body: { items } });
  const changes = (code, since = 0) => call('GET', `/v1/changes?since=${since}`, { code });
  return { db, call, join, push, changes, stop: () => server.close() };
}

export const b64 = v => Buffer.from(v).toString('base64');
export const player = (key, data, changed = 1000) => ({ kind: 'player', key, changed, data: b64(data) });
export const round = (key, data, changed = 1000, strokes = 72) => ({
  kind: 'round', key, changed, data: b64(data),
  result: {
    course: 'majestic', courseName: 'Majestic Springs', started: 1_766_000_000_000, format: 'stroke', finished: true, gimmes: false, autoPutt: true, boost: false,
    players: [{ id: 'sam-id', tee: 'White', holes: 18, strokes, par: 72, handicap: 8.5 }, { id: '', tee: 'Red', holes: 18, strokes: 90, par: 72, handicap: 0 }],
  },
});
