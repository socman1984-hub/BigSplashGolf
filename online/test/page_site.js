// The website on this PC with its My golf page reading a backup server on this PC, and a made-up account to
// look at: node online/test/page_site.js [server] [port], with the server running (npm run dev). It says the
// account's code. The page itself is served as it is but for the server's address.
import { createServer } from 'node:http';
import { readFile, readdir } from 'node:fs/promises';
import { extname, join, normalize, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { deflateSync } from 'node:zlib';
import { createHash, randomBytes } from 'node:crypto';
import { lock, keyOf, tokenOf } from './lock.js';
import { decodeRound } from '../../docs/my-golf/round.js';

const DOCS = fileURLToPath(new URL('../../docs/', import.meta.url)), LIVE = 'https://api.bigsplashgolf.com';
export const ROUNDS = fileURLToPath(new URL('./rounds/', import.meta.url));
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.svg': 'image/svg+xml', '.jpg': 'image/jpeg', '.png': 'image/png' };

export function serveSite(server, port = 0) {
  const s = createServer(async (q, r) => {
    const path = normalize(join(DOCS, decodeURIComponent(new URL(q.url, 'http://x').pathname)));
    try {
      if (!path.startsWith(DOCS.replace(/[\\/]$/, '') + sep)) throw new Error('outside');
      let b = await readFile(path);
      if (path.endsWith('my-golf.html')) b = b.toString().replaceAll(LIVE, server);
      r.writeHead(200, { 'content-type': TYPES[extname(path)] ?? 'application/octet-stream', 'cache-control': 'no-store' }).end(b);
    } catch { r.writeHead(404).end(); }
  });
  return new Promise(ok => s.listen(port, '127.0.0.1', () => ok({ url: `http://127.0.0.1:${s.address().port}`, stop: () => { s.closeAllConnections(); s.close(); } })));
}

export const newCode = () => Array.from(randomBytes(20), b => '0123456789ABCDEFGHJKMNPQRSTVWXYZ'[b & 31]).join('');
const scrambled = v => createHash('sha256').update(v).digest('hex').slice(0, 32);

// A course drawn round a made-up round's tees and flags, as a shared course file has one
export function madeUpCourse(R) {
  const features = { rough: [], native: [], woods: [], fairway: [], tee: [], green: [], bunker: [], water: [] }, trees = [];
  const blob = (x, z, rx, rz, n = 28, wave = 0.12) => ({ hole: false, pts: Array.from({ length: n }, (_, i) => { const a = i * 2 * Math.PI / n, k = 1 + wave * Math.sin(3 * a + x); return [x + rx * k * Math.cos(a), z + rz * k * Math.sin(a)]; }) });
  R.holes.forEach((H, i) => {
    const [x0, , z0] = H.tee, [x1, , z1] = H.pin, len = z1 - z0, side = i % 2 ? 1 : -1;
    features.tee.push({ hole: false, pts: [[x0 - 5, z0 - 7], [x0 + 5, z0 - 7], [x0 + 5, z0 + 6], [x0 - 5, z0 + 6]] });
    features.green.push(blob(x1, z1 + 1, 12, 14));
    if (H.par > 3) features.fairway.push({ hole: false, pts: [0.25, 0.45, 0.65, 0.85, 0.95].flatMap(f => [[x0 + 15 + 5 * side * Math.sin(f * 6), z0 + len * f]]).concat([0.95, 0.85, 0.65, 0.45, 0.25].map(f => [x0 - 15 + 5 * side * Math.sin(f * 6), z0 + len * f])) });
    features.bunker.push(blob(x1 + 20 * side, z1 - 8, 6, 9), blob(x1 - 19 * side, z1 + 6, 5, 7));
    if (i % 3 === 0) features.water.push(blob(x0 + 52 * side, z0 + len * 0.6, 18, 42));
    features.woods.push(blob(x0 - 75 * side, z0 + len * 0.5, 22, len * 0.45, 40, 0.06));
    for (let k = 0; k < 26; k++) trees.push([x0 - side * (52 + (k * 37) % 45), z0 + len * k / 26 + (k * 13) % 9]);
  });
  return { format: 'OpenTeeGolf course', version: 2, id: R.courseId, name: R.course, location: 'Made up', holes: R.holes.length, course: {}, real: { features, trees }, files: {} };
}

// A made-up account, sent as the game sends one: { code, token, words } (words: what should never leave the browser)
export async function madeUpAccount(server, { rounds = true, folder = ROUNDS } = {}) {
  const code = newCode(), key = randomBytes(32), token = tokenOf(code);
  const call = async (path, body) => {
    const r = await fetch(server + path, { method: 'POST', headers: { authorization: `Bearer ${token}` }, body: JSON.stringify(body) });
    if (!r.ok) throw new Error(`${path}: ${r.status} ${await r.text()}`);
  };
  await call('/v1/account', { token, box: lock(keyOf(code), 'key', key).toString('base64') });
  const items = [], put = (kind, k, data, more) => items.push({ kind, key: k, changed: 1_700_000_000_000, data: (kind === 'bag' ? Buffer.from(data) : lock(key, `${kind}/${k}`, data)).toString('base64'), ...more });
  if (rounds) {
    const profile = (id, name, handicap) => put('player', id, Buffer.from(JSON.stringify({ id, name, colour: { r: 0.1, g: 0.4, b: 1, a: 1 }, handicap, bLeftHanded: false, tee: '', rounds: [] })));
    profile('test-alex', 'Alex', 14);
    profile('test-sam', '<img src=x onerror=alert(1)>', 22);   // (a name that would do harm if it were ever read as HTML)
    put('bag', 'all', 'DR,W3,H4,I5,I6,I7,I8,I9,PW,SW,PT');
    put('game', '2026-12-01T18:30:00.000Z long', Buffer.from(JSON.stringify({ when: '2026-12-01T18:30:00.000Z', kind: 'long', title: 'Long drive', describe: '3 balls each, a 50 yd grid', where: '', winner: 0, shots: 3, players: [{ name: 'Alex', score: 0, bestM: 251.5, balls: 3, counted: 2 }, { name: 'Sam', score: 0, bestM: 230.1, balls: 3, counted: 3 }] })));
    let first = null;
    for (const f of (await readdir(folder)).filter(f => f.endsWith('.otground'))) {
      const b = await readFile(join(folder, f)), name = Buffer.from(f), R = await decodeRound(new Uint8Array(b));
      if (!first || R.holes.length > first.holes.length) first = R;
      put('round', `${f.slice(0, 15)}-${scrambled(f)}`, Buffer.concat([Buffer.from([name.length & 255, name.length >> 8]), name, b]), {
        result: { course: scrambled('made up'), started: Math.max(0, R.start), format: 'stroke', finished: R.finished, gimmes: false, autoPutt: false, boost: false, players: [{ id: 'test-alex', tee: 'White', holes: R.holes.length, strokes: 80, par: 72, handicap: 14 }] },
      });
    }
    const course = Buffer.from(JSON.stringify(madeUpCourse(first))), size = Buffer.alloc(4);
    size.writeUInt32LE(course.length);
    put('course', scrambled('course'), Buffer.concat([size, deflateSync(course)]));
  }
  for (let i = 0; i < items.length; i += 5) await call('/v1/push', { items: items.slice(i, i + 5) });
  return { code, token, words: [code, code.match(/.{5}/g).join('-'), 'Willow_Bend', 'Willow', 'Alex', key.toString('base64'), key.toString('hex'), keyOf(code).toString('base64'), keyOf(code).toString('hex')] };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const server = process.argv[2] ?? 'http://127.0.0.1:8791', site = await serveSite(server, Number(process.argv[3] ?? 8792));
  console.log(`${site.url}/my-golf.html`);
  console.log(`A made-up account: ${(await madeUpAccount(server)).code}`);
  console.log(`An empty one: ${(await madeUpAccount(server, { rounds: false })).code}`);
}
