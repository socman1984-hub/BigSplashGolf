// Voices recorded ahead of time (commentators in pairs: Arthur and Walt, Grant and Pat): one file for each pair with
// every line and phrase they say, <data>/caddie/recorded/<pair>.voices. Optional: without the file they can't be
// chosen, and nothing else changes. What they say is lib/commentary-recorded.js. The pairs in OFFERED can be
// downloaded from the game's Commentary page (recordedGet, below).
//
// The file: "OTGVOX1\n", the length of what's next (4 bytes), that much JSON - { id, name, made, rate, voices:
// { arthur: { name, clips: { "On the green.": [start, samples, phrase] } } } } - then the sound, each clip on its own:
// 16-bit speech in 4 bits a sample (IMA ADPCM), start in bytes from the end of the JSON. phrase: 1 for one that's
// joined on to a line (a distance, a score), said a little under it.

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

const MAGIC = 'OTGVOX1\n';
const JOIN = 0.2, UNDER = 0.8;   // (the breath between the parts of a line, in seconds, and 2 dB: as a distance falls away in speech)

const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767];
const MOVE = [-1, -1, -1, -1, 2, 4, 6, 8];
// (one step of the decoder, which the encoder follows too, so the two never drift apart)
function next(s, code) {
  const step = STEP[s.i];
  let d = step >> 3;
  if (code & 4) d += step;
  if (code & 2) d += step >> 1;
  if (code & 1) d += step >> 2;
  s.v = Math.max(-32768, Math.min(32767, s.v + (code & 8 ? -d : d)));
  s.i = Math.max(0, Math.min(88, s.i + MOVE[code & 7]));
  return s.v;
}
export function squeeze(samples) {
  const out = Buffer.alloc((samples.length + 1) >> 1), s = { v: 0, i: 0 };
  for (let n = 0; n < samples.length; n++) {
    let d = Math.round(Math.max(-1, Math.min(1, samples[n])) * 32767) - s.v, code = 0, step = STEP[s.i];
    if (d < 0) { code = 8; d = -d; }
    if (d >= step) { code |= 4; d -= step; }
    step >>= 1;
    if (d >= step) { code |= 2; d -= step; }
    step >>= 1;
    if (d >= step) code |= 1;
    next(s, code);
    out[n >> 1] |= n & 1 ? code << 4 : code;
  }
  return out;
}
export function unsqueeze(bytes, count) {
  const out = new Float32Array(count), s = { v: 0, i: 0 };
  for (let n = 0; n < count; n++) out[n] = next(s, n & 1 ? bytes[n >> 1] >> 4 : bytes[n >> 1] & 15) / 32767;
  return out;
}

// A pair's file written: { id, name, rate, voices: { arthur: { name, clips: [[text, samples, phrase]] } } }
export function writeRecorded(file, { id, name, rate, voices }) {
  const head = { id, name, made: new Date().toISOString(), rate, voices: {} }, sound = [];
  let at = 0;
  for (const [v, { name: who, clips }] of Object.entries(voices)) {
    head.voices[v] = { name: who, clips: {} };
    for (const [text, samples, phrase] of clips) {
      const b = squeeze(samples);
      head.voices[v].clips[text] = phrase ? [at, samples.length, 1] : [at, samples.length];
      sound.push(b);
      at += b.length;
    }
  }
  const json = Buffer.from(JSON.stringify(head)), size = Buffer.alloc(4);
  size.writeUInt32LE(json.length);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(`${file}.part`, Buffer.concat([Buffer.from(MAGIC), size, json, ...sound]));
  fs.renameSync(`${file}.part`, file);
}

let dir = '';
export function initRecorded(dataDir) { dir = path.join(dataDir, 'recorded'); }

let packs = { key: '', list: [] };
// The pairs there are, each file's list read once (and again if the files change)
function there() {
  let files = [];
  try {
    files = fs.readdirSync(dir).filter((f) => f.endsWith('.voices')).map((f) => {
      const file = path.join(dir, f), st = fs.statSync(file);
      return { file, size: st.size, t: st.mtimeMs };
    });
  } catch { /* (none) */ }
  const key = files.map((f) => `${f.file}|${f.size}|${f.t}`).join('\n');
  if (key === packs.key) return packs.list;
  const list = [];
  for (const { file, size } of files) {
    let fd;
    try {
      fd = fs.openSync(file, 'r');
      const top = Buffer.alloc(12);
      fs.readSync(fd, top, 0, 12, 0);
      const n = top.readUInt32LE(8);
      if (top.toString('latin1', 0, 8) !== MAGIC || 12 + n > size) throw new Error('not a voices file');
      const b = Buffer.alloc(n);
      fs.readSync(fd, b, 0, n, 12);
      const head = JSON.parse(b.toString('utf8'));
      // (a file that was only half copied: not offered, rather than lines missing half way round)
      for (const v of Object.values(head.voices)) for (const [at, count] of Object.values(v.clips)) if (12 + n + at + ((count + 1) >> 1) > size) throw new Error('part of it is missing');
      list.push({ ...head, file, from: 12 + n });
    } catch (err) { console.log(`The recorded voices in ${path.basename(file)} can't be used: ${err.message}`); }
    finally { if (fd !== undefined) fs.closeSync(fd); }
  }
  packs = { key, list };
  return list;
}

const find = (voice) => { for (const p of there()) if (Object.hasOwn(p.voices, voice)) return { pack: p, voice: p.voices[voice] }; return null; };

// For the game's menu: [{ id, name, voices: ["recorded:arthur", "recorded:walt"], names: ["Arthur", "Walt"] }]
export const recordedPairs = () => there().map((p) => ({ id: p.id, name: p.name, voices: Object.keys(p.voices).map((v) => `recorded:${v}`), names: Object.values(p.voices).map((v) => v.name) }));
export const recordedVoice = (voice) => !!find(voice);
export const recordedName = (voice) => find(voice)?.voice.name || '';
export const recordedMade = (voice) => find(voice)?.pack.made || '';
export const recordedHas = (voice, text) => { const f = find(voice); return !!f && Object.hasOwn(f.voice.clips, text); };

// A line as the clips it's made of, the longest that fit first; null if some of it was never recorded
export function recordedParts(voice, text) {
  const clips = find(voice)?.voice.clips;
  if (!clips) return null;
  const words = String(text || '').trim().split(/\s+/);
  const dead = new Set();
  const from = (i) => {
    if (i === words.length) return [];
    if (dead.has(i)) return null;
    for (let j = words.length; j > i; j--) {
      const t = words.slice(i, j).join(' ');
      if (!Object.hasOwn(clips, t)) continue;
      const rest = from(j);
      if (rest) return [t, ...rest];
    }
    dead.add(i);
    return null;
  };
  return words[0] ? from(0) : null;
}

// The line's sound: { samples, rate }, its parts joined with a breath between them
export function recordedSay(voice, text) {
  const f = find(voice), parts = f && recordedParts(voice, text);
  if (!parts) throw new Error(f ? "That line isn't one of theirs" : "Those recorded voices aren't on this computer");
  const { pack } = f, rate = pack.rate, breath = Math.round(JOIN * rate);
  const fd = fs.openSync(pack.file, 'r');
  try {
    const got = parts.map((t, i) => {
      const [at, count, phrase] = f.voice.clips[t], b = Buffer.alloc((count + 1) >> 1);
      fs.readSync(fd, b, 0, b.length, pack.from + at);
      const s = unsqueeze(b, count);
      return i && phrase ? s.map((x) => x * UNDER) : s;
    });
    const samples = new Float32Array(got.reduce((a, s) => a + s.length, breath * (got.length - 1)));
    let n = 0;
    for (const s of got) { samples.set(s, n); n += s.length + breath; }
    return { samples, rate };
  } finally { fs.closeSync(fd); }
}

// ---- the pairs there are to download

// Each on a GitHub pre-release of its own ("voices-1"), which the game's updater passes over. A pair recorded again
// goes up under a new tag: what's at an address never changes, so the size and checksum here hold.
// unreal/publish_release.py won't publish a version whose voices aren't up
export const OFFERED = [
  { id: 'grant-pat', name: 'Grant and Pat', size: 100448303, sha256: '41bf170c0cb1f213b3dcbeebbfa096b3b067b1bb6c918c5f907cfa75be34857f',
    url: 'https://github.com/socman1984-hub/BigSplashGolf/releases/download/voices-1/grant-pat.voices' },
];
const QUIET = 30000, TRIES = 4;   // (nothing for half a minute: the line's dropped, and it carries on from where it was)

const getting = {};   // (by id: { state: 'run' | 'failed', done, message, stop })
// For the game's menu: those not on this computer yet, and how far any download has got
export function recordedOffers() {
  const have = new Set(there().map((p) => p.id));
  return OFFERED.filter((o) => !have.has(o.id)).map((o) => {
    const g = getting[o.id];
    return { id: o.id, name: o.name, mb: Math.round(o.size / 1e6), state: g?.state || 'idle', frac: g ? Math.min(1, g.done / o.size) : 0, message: g?.message || '' };
  });
}

// (what went wrong, for a player to read)
function why(err) {
  const code = err.code || err.cause?.code || '';
  if (code === 'ENOSPC') return 'the disk is full';
  if (code === 'EACCES' || code === 'EPERM') return "the game isn't allowed to write to its folder";
  if (err.plain) return err.message;
  return 'the connection was lost. Check your internet and try again';
}
const plain = (message, last = false) => Object.assign(new Error(message), { plain: true, last });

// One go at it, from wherever the last one got to
async function fetchOn(offer, part, g) {
  let at = 0;
  try { at = fs.statSync(part).size; } catch { /* (from the start) */ }
  if (at > offer.size) { fs.rmSync(part, { force: true }); at = 0; }
  g.done = at;
  if (at === offer.size) return;
  const quiet = new AbortController();
  let timer = setTimeout(() => quiet.abort(), QUIET);
  const heard = () => { clearTimeout(timer); timer = setTimeout(() => quiet.abort(), QUIET); };
  let fd;
  try {
    const from = (process.env.OTG_VOICES_URL ? `${process.env.OTG_VOICES_URL}/${offer.id}.voices` : offer.url);   // (a test's own server; the checksum's the same)
    const r = await fetch(from, { headers: at ? { Range: `bytes=${at}-` } : {}, signal: AbortSignal.any([quiet.signal, g.stop.signal]) });
    if (r.status === 404) throw plain("they aren't there to download at the moment. Try again later", true);
    if (!r.ok) throw plain(`the download site answered ${r.status}. Try again later`);
    if (r.status !== 206) at = g.done = 0;   // (the whole of it again)
    fs.mkdirSync(path.dirname(part), { recursive: true });
    fd = fs.openSync(part, at ? 'a' : 'w');
    for await (const chunk of r.body) {
      heard();
      // (a network's sign-in page, say, in place of the file)
      if (!g.done && Buffer.from(chunk).toString('latin1', 0, 8) !== MAGIC.slice(0, chunk.length)) throw plain("your network sent something else in their place. Check that you're signed in to it, then try again", true);
      if (g.done + chunk.length > offer.size) throw plain("what came wasn't the voices", true);
      fs.writeSync(fd, chunk);
      g.done += chunk.length;
    }
  } finally {
    clearTimeout(timer);
    if (fd !== undefined) fs.closeSync(fd);
  }
  if (g.done < offer.size) throw new Error('cut short');
}
async function checksum(file) {
  const h = crypto.createHash('sha256');
  for await (const b of fs.createReadStream(file)) h.update(b);
  return h.digest('hex');
}

// A pair downloaded, in the background: how it's going is in recordedOffers. Kept under another name until it's all
// there and is what it should be. Asked for again after it failed (or the game was closed), it carries on
export function recordedGet(id, { wait = 2000 } = {}) {
  const offer = OFFERED.find((o) => o.id === id);
  if (!offer) throw Object.assign(new Error('No such voices'), { code: 404 });
  if (getting[id]?.state === 'run' || there().some((p) => p.id === id)) return { ok: true };
  const g = getting[id] = { state: 'run', done: 0, message: '', stop: new AbortController() };
  const file = path.join(dir, `${id}.voices`), part = `${file}.download`;
  g.over = (async () => {
    try {
      for (let n = 1; ; n++) {
        try { await fetchOn(offer, part, g); break; } catch (err) {
          if (g.stop.signal.aborted || err.last || n >= TRIES || /^E(NOSPC|ACCES|PERM)$/.test(err.code || '')) throw err;
          await new Promise((done) => setTimeout(done, wait * n));
          if (g.stop.signal.aborted) throw err;
        }
      }
      if (await checksum(part) !== offer.sha256) { fs.rmSync(part, { force: true }); throw plain("what came wasn't the voices. Try again"); }
      fs.renameSync(part, file);
      delete getting[id];
    } catch (err) {
      if (g.stop.signal.aborted) { fs.rmSync(part, { force: true }); delete getting[id]; return; }
      g.state = 'failed';
      g.message = why(err);
      if (err.plain && err.last) fs.rmSync(part, { force: true });
      console.log(`The voices ${id} couldn't be downloaded: ${err.message}`);
    }
  })();
  return { ok: true };
}
// Stopped by the player: what had come is thrown away
export function recordedStop(id) {
  const g = getting[id];
  if (g?.state === 'run') g.stop.abort();
  return { ok: true };
}
// (a test's: until it's finished, one way or the other)
export const recordedOver = (id) => getting[id]?.over || Promise.resolve();
