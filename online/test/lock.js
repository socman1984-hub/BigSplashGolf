// The game's lock (OTGBackupLock.cpp), written again apart from it with Node's own crypto, for the tests
// that look into what it sent: node online/test/lock.js, with [{ do, ... }] as JSON in, answers as JSON out.
import { createCipheriv, createDecipheriv, createHash, randomBytes } from 'node:crypto';

function hash(...parts) {
  const h = createHash('sha256');
  for (const p of parts.map(p => Buffer.from(p))) { const n = Buffer.alloc(4); n.writeUInt32LE(p.length); h.update(n).update(p); }
  return h.digest();
}
export const tokenOf = code => hash('Big Splash Golf backup token', code).toString('hex');
export const keyOf = code => hash('Big Splash Golf backup key', code);

export function lock(key, id, data) {
  const nonce = randomBytes(12), c = createCipheriv('aes-256-gcm', key, nonce).setAAD(Buffer.from(id));
  return Buffer.concat([Buffer.from([1]), nonce, c.update(data), c.final(), c.getAuthTag()]);
}
export function unlock(key, id, b) {
  if (b[0] !== 1) throw new Error('not locked');
  const c = createDecipheriv('aes-256-gcm', key, b.subarray(1, 13)).setAAD(Buffer.from(id)).setAuthTag(b.subarray(-16));
  return Buffer.concat([c.update(b.subarray(13, -16)), c.final()]);
}

const raw = s => Buffer.from(s, 'base64');
const jobs = {
  // (a new account's code, key and what to open it with)
  open({ code, key = randomBytes(32).toString('base64') }) { return { token: tokenOf(code), key, box: lock(keyOf(code), 'key', raw(key)).toString('base64') }; },
  token: ({ code }) => tokenOf(code),
  key: ({ code, box }) => unlock(keyOf(code), 'key', raw(box)).toString('base64'),
  lock: ({ key, id, data }) => lock(raw(key), id, raw(data)).toString('base64'),
  unlock: ({ key, id, data }) => unlock(raw(key), id, raw(data)).toString('base64'),
};
if (process.argv[1]?.endsWith('lock.js')) {
  let s = '';
  for await (const part of process.stdin) s += part;
  console.log(JSON.stringify(JSON.parse(s).map(j => jobs[j.do](j))));
}
