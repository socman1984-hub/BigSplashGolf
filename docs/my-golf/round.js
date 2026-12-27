// Reads a round file (.otground) as the game writes it: OTGHistory.cpp, HistRoundIO. Metres, seconds, mph,
// degrees and rpm, as kept; positions are [east, up, north] on the course.
import { unzip } from './open.js';

const ZIPPED = 0x5A47544F, ROUND = 0x484754F4, NEWEST = 3, MOST = 64 * 1024 * 1024;

// which launch monitor numbers a shot has (OTGShotData)
export const SENT = {
  ballSpeed: 1, launch: 2, direction: 4, totalSpin: 8, backSpin: 16, sideSpin: 32, spinAxis: 64, lmCarry: 128,
  clubSpeed: 256, attack: 512, face: 1024, path: 2048, loft: 4096, smash: 8192,
};
const BALL = 127, CLUB = 256 | 512 | 1024 | 2048 | 8192;
// otg::Surface, and EOTGShotEnd
export const LIE = { water: 1, green: 2, fringe: 3, fairway: 4, tee: 5, firstCut: 6, rough: 7, deepRough: 8, native: 9, path: 10, sand: 11, oob: 12 };
export const END = { rest: 0, holed: 1, water: 2, oob: 3 };

class Reader {
  constructor(b) { this.b = b; this.v = new DataView(b.buffer, b.byteOffset, b.byteLength); this.at = 0; }
  take(n) { const at = this.at; if (n < 0 || at + n > this.b.length) throw new Error('cut short'); this.at += n; return at; }
  u8() { return this.v.getUint8(this.take(1)); }
  i8() { return this.v.getInt8(this.take(1)); }
  u16() { return this.v.getUint16(this.take(2), true); }
  i16() { return this.v.getInt16(this.take(2), true); }
  u32() { return this.v.getUint32(this.take(4), true); }
  i32() { return this.v.getInt32(this.take(4), true); }
  f32() { const x = this.v.getFloat32(this.take(4), true); return Number.isFinite(x) ? x : 0; }
  bool() { return this.u32() !== 0; }
  vec() { return [this.f32(), this.f32(), this.f32()]; }
  // (100 ns since the year 1, in the player's own time: as if it were UTC)
  time() { return Number((this.v.getBigInt64(this.take(8), true) - 621355968000000000n) / 10000n); }
  // (its length with the 0 at its end: below nothing, it's in UTF-16)
  string() {
    const n = this.i32();
    if (n >= 0) { const at = this.take(n); return new TextDecoder('latin1').decode(this.b.subarray(at, at + Math.max(0, n - 1))); }
    const at = this.take(-2 * n);
    return new TextDecoder('utf-16le').decode(this.b.subarray(at, at - 2 * n - 2));
  }
}

function player(r) {
  const p = { id: r.string(), name: r.string(), tee: r.string(), team: r.string(), color: [r.f32(), r.f32(), r.f32(), r.f32()], handicap: r.f32(), side: r.u8(), leftHanded: r.bool() };
  p.who = p.id || `name:${p.name}`;   // (the same player across rounds: FOTGHistoryPlayer::Key)
  return p;
}
function score(r) {
  const s = { strokes: r.i8(), putts: r.i8(), penalties: r.i8(), fairway: r.i8(), gir: r.i8() }, flags = r.u8();
  return { ...s, picked: !!(flags & 1), shared: !!(flags & 2), mulligans: flags >> 2 & 15 };
}
function hole(r) {
  const h = { number: r.u8(), par: r.u8(), index: r.u8(), length: r.f32(), tee: r.vec(), pin: r.vec(), scores: [] };
  const n = r.i32();
  if (n < 0 || n > 64) throw new Error('not a round');
  for (let i = 0; i < n; i++) h.scores.push(score(r));
  return h;
}
function shot(r, version) {
  const s = {
    player: r.u8(), side: r.u8(), hole: r.u8(), stroke: r.u8(), penalty: r.u8(), lie: r.u8(), landed: r.u8(), ended: r.u8(), end: Math.min(r.u8(), 3), club: r.string(),
    ballSpeed: r.f32(), launch: r.f32(), direction: r.f32(), backSpin: r.f32(), sideSpin: r.f32(), totalSpin: r.f32(), spinAxis: r.f32(),
    clubSpeed: 0, attack: 0, face: 0, path: 0, smash: 0, loft: 0, lmCarry: 0, source: '',
  };
  const club = r.bool();
  if (club) Object.assign(s, { clubSpeed: r.f32(), attack: r.f32(), face: r.f32(), path: r.f32(), smash: r.f32() });
  if (version >= 2) Object.assign(s, { sent: r.u16(), source: r.string(), loft: r.f32(), lmCarry: r.f32() });   // (the monitor's carry: yards)
  else s.sent = BALL | (club ? CLUB : 0);
  Object.assign(s, { carry: r.f32(), total: r.f32(), offline: r.f32(), apex: r.f32(), fromPin: r.f32(), toPin: r.f32(), heading: r.f32(), start: r.vec(), rest: r.vec(), secs: r.u32(), carryT: r.f32() });
  if (version >= 3 && r.bool()) s.conditions = { windMps: r.f32(), windFrom: r.f32(), tempC: r.f32(), humidity: r.f32(), pressure: r.f32(), rain: r.f32(), wet: r.f32(), cloud: r.f32(), fog: r.f32(), stimp: r.f32() };
  // (its flight: the first point, then centimetres and milliseconds from the one before)
  s.points = [];
  s.times = [];
  const n = r.u16();
  if (!n) return s;
  const first = r.vec(), at = [0, 0, 0];
  let ms = 0;
  s.points.push(first);
  s.times.push(0);
  for (let i = 1; i < n; i++) {
    for (let k = 0; k < 3; k++) at[k] += r.i16();
    ms += r.u16();
    s.points.push(first.map((v, k) => v + at[k] / 100));
    s.times.push(ms / 1000);
  }
  return s;
}

export async function decodeRound(bytes) {
  let b = bytes;
  const head = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (b.length >= 8 && head.getUint32(0, true) === ZIPPED) {
    const size = head.getInt32(4, true);
    if (size <= 0 || size > MOST) throw new Error('not a round');
    b = await unzip(b.subarray(8), size);
    if (b.length !== size) throw new Error('cut short');
  }
  const r = new Reader(b);
  if (r.u32() !== ROUND) throw new Error('not a round');
  const version = r.u8();
  if (!version || version > NEWEST) throw new Error('a newer kind of round');
  const R = { courseId: r.string(), course: r.string(), tee: r.string(), pin: r.string(), format: r.string(), formatName: r.string() };
  const flags = r.u8();
  ['handicaps', 'online', 'finished', 'autoPutt', 'boost', 'gimmes'].forEach((k, i) => { R[k] = !!(flags >> i & 1); });
  Object.assign(R, { start: r.time(), end: r.time(), holesPlanned: r.i32(), weatherKey: r.string(), weather: r.string(), windMph: r.f32(), tempC: r.f32() });
  const [np, nh, ns] = [r.i32(), r.i32(), r.i32()];
  if (np < 0 || np > 64 || nh < 0 || nh > 255 || ns < 0 || ns > 20000) throw new Error('not a round');
  R.players = Array.from({ length: np }, () => player(r));
  R.holes = Array.from({ length: nh }, () => hole(r));
  R.shots = Array.from({ length: ns }, () => shot(r, version));
  return R;
}
