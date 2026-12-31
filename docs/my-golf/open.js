// Opens a player's online backup in their own browser: the game's lock (OTGBackupLock.cpp) with WebCrypto,
// and the two calls that read the backup. The sync code and the keys made from it stay here: the server is
// sent the token and nothing else, and nothing here can change what it keeps.

export const FORMAT = 2;   // (how the server keeps things: online/src/check.js)

// Something to tell the player: kind is 'code', 'busy', 'offline', 'server', 'format' or 'browser'
export class Trouble extends Error {
  constructor(kind, message) { super(message); this.kind = kind; }
}

const utf8 = s => new TextEncoder().encode(s);
const hex = b => Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
export const text = b => new TextDecoder().decode(b);
export function fromBase64(s) {
  const raw = atob(s), out = new Uint8Array(raw.length);
  for (let i = 0; i < raw.length; i++) out[i] = raw.charCodeAt(i);
  return out;
}
export const toBase64 = b => btoa(String.fromCharCode(...b));

// Each part goes in after its length (4 bytes, low first), so no two sets of parts read the same
async function hash(...parts) {
  const bytes = parts.map(p => (typeof p === 'string' ? utf8(p) : p));
  const all = new Uint8Array(bytes.reduce((n, b) => n + 4 + b.length, 0));
  let at = 0;
  for (const b of bytes) {
    new DataView(all.buffer).setUint32(at, b.length, true);
    all.set(b, at + 4);
    at += 4 + b.length;
  }
  return new Uint8Array(await crypto.subtle.digest('SHA-256', all));
}

// A code as typed, with or without its dashes, as the game reads it (BackupTidy): null if it can't be one
export function tidy(typed) {
  const code = typed.toUpperCase().replace(/[\s\u2010-\u2015-]/g, '').replace(/O/g, '0').replace(/[IL]/g, '1');
  return /^[0-9A-Z]{20}$/.test(code) ? code : null;
}

// What a code opens: the token the server knows the account by, and what opens the account's key
export async function passOf(code) {
  return { token: hex(await hash('Big Splash Golf backup token', code)), codeKey: await hash('Big Splash Golf backup key', code) };
}

const keyFor = bytes => crypto.subtle.importKey('raw', bytes, 'AES-GCM', false, ['decrypt']);

// A locked thing: a 1, 12 bytes of nonce, what's locked, 16 of tag. id: what it was locked as
export async function unlock(key, id, b) {
  if (b.length < 29 || b[0] !== 1) throw new Error('not locked');
  return new Uint8Array(await crypto.subtle.decrypt({ name: 'AES-GCM', iv: b.subarray(1, 13), additionalData: utf8(id) }, key, b.subarray(13)));
}

// zlib, never more than `most` bytes however small it came
export async function unzip(b, most) {
  const reader = new Blob([b]).stream().pipeThrough(new DecompressionStream('deflate')).getReader();
  const parts = [];
  let size = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    size += value.length;
    if (size > most) { reader.cancel().catch(() => {}); throw new Error('too big'); }
    parts.push(value);
  }
  const out = new Uint8Array(size);
  let at = 0;
  for (const p of parts) { out.set(p, at); at += p.length; }
  return out;
}

async function ask(server, path, token) {
  let r, said;
  try {
    r = await fetch(server + path, {
      headers: { authorization: `Bearer ${token}` }, signal: AbortSignal.timeout(60_000),
      cache: 'no-store', credentials: 'omit', redirect: 'error', referrerPolicy: 'no-referrer',
    });
    said = await r.json();
  } catch {
    throw new Trouble('offline', 'Couldn’t reach the online backup. Check your internet connection and try again.');
  }
  if (r.ok) return said;
  if (r.status === 401) throw new Trouble('code', 'That sync code doesn’t work. Check it against the Online backup page in the game. If you’ve made a new code there, use that one. We may also have wiped the backups while testing: the game’s Online backup page says how to start again.');
  if (r.status === 429) throw new Trouble('busy', 'Too many tries just now. Wait a minute, then try again.');
  throw new Trouble('server', 'The online backup had a problem. Your data is safe. Try again in a few minutes.');
}

export function canOpen() {
  return !!globalThis.crypto?.subtle && typeof DecompressionStream === 'function' && typeof AbortSignal.timeout === 'function';
}

// Everything in the backup, opened: { players, bags, rounds: [{ key, name, bytes }], games, courses, unread }.
// A course is big and only wanted for a map: courses() opens one when it's asked for
export async function readBackup(server, pass, progress = () => {}) {
  if (!canOpen()) throw new Trouble('browser', 'This browser is too old to open your backup. Update it, or use another one.');
  const account = await ask(server, '/v1/account', pass.token);
  let key;
  try {
    key = await keyFor(await unlock(await keyFor(pass.codeKey), 'key', fromBase64(account.box)));
  } catch {
    throw new Trouble('server', 'Your backup answered, but this code couldn’t open it. Get a new code on the game’s Online backup page and try that.');
  }
  const out = { players: [], bags: new Map(), rounds: [], games: [], courses: [], unread: 0 };
  let since = 0, seen = 0;
  for (;;) {
    const page = await ask(server, `/v1/changes?since=${since}`, pass.token);
    if (page.format !== FORMAT) throw new Trouble('format', 'The online backup has changed since this page was made. Reload the page and try again.');
    for (const it of page.items) {
      seen++;
      if (it.deleted) continue;
      const id = `${it.kind}/${it.key}`;
      try {
        const raw = fromBase64(it.data);
        if (it.kind === 'bag') { out.bags.set(it.key, text(raw).split(',')); continue; }
        if (it.kind === 'course') { out.courses.push(() => unlock(key, id, raw)); continue; }
        const b = await unlock(key, id, raw);
        if (it.kind === 'player') out.players.push(JSON.parse(text(b)));
        else if (it.kind === 'game') {
          // (the clubs' calibrations are kept beside the range games: not one to show)
          const g = JSON.parse(text(b));
          if (g.kind !== 'calibration') out.games.push(g);
        }
        else if (it.kind === 'round') {
          // (its file's name in front: 2 bytes of its length, low first)
          const n = b[0] | b[1] << 8;
          out.rounds.push({ key: it.key, name: text(b.subarray(2, 2 + n)), bytes: b.slice(2 + n) });
        }
      } catch { out.unread++; }
    }
    progress(seen, Math.max(seen, account.items));
    if (!page.more) return out;
    if (!(page.next > since)) throw new Trouble('server', 'The online backup had a problem. Try again in a few minutes.');
    since = page.next;
  }
}
