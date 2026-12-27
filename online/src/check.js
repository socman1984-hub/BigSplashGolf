// What a push may hold: checked here, before the database sees any of it.

import { readToken } from './code.js';

export const KINDS = ['player', 'bag', 'round', 'game', 'course'];
// (the game sends nothing to a server that keeps things another way than it knows)
export const FORMAT = 2;
export const LIMITS = {
  body: 1_500_000,          // bytes in one request
  item: 500_000,            // bytes in one item (a round of one player is about 10,000)
  push: 10,                 // items in one push (D1's free plan allows 50 queries a request)
  items: 10_000,            // an account's items...
  bytes: 20_000_000,        // ... and all their bytes (thousands of rounds, or 200 courses)
  players: 16,              // in a round
  // The whole database's bytes, of the 500 MB D1's free plan allows: past the first there are no new accounts,
  // so those already here carry on; past the second nothing's added, and deleting still works
  newRoom: 400_000_000,
  room: 470_000_000,
};

// Something wrong with the request: said to the game as { error, message }
export class Refused extends Error {
  constructor(status, error, message) { super(message); this.status = status; this.error = error; }
}
const bad = message => new Refused(400, 'bad-request', message);

const isObject = v => v !== null && typeof v === 'object' && !Array.isArray(v);

function text(v, name, max, min = 0) {
  if (typeof v !== 'string' || v.length < min || v.length > max || /[\u0000-\u001f\u007f]/.test(v)) throw bad(`${name} isn't right`);
  return v;
}
function whole(v, name, min, max) {
  if (!Number.isSafeInteger(v) || v < min || v > max) throw bad(`${name} isn't right`);
  return v;
}
function number(v, name, min, max) {
  if (typeof v !== 'number' || !(v >= min && v <= max)) throw bad(`${name} isn't right`);
  return v;
}
function flag(v, name) {
  if (typeof v !== 'boolean') throw bad(`${name} isn't right`);
  return v ? 1 : 0;
}

function bytes(v) {
  if (typeof v !== 'string' || !v) throw bad("data isn't right");
  if (v.length > Math.ceil(LIMITS.item / 3) * 4) throw new Refused(413, 'too-big', 'That item is too big to back up');
  let raw;
  try { raw = atob(v); } catch { throw bad("data isn't base64"); }
  if (raw.length > LIMITS.item) throw new Refused(413, 'too-big', 'That item is too big to back up');
  const out = new Uint8Array(raw.length);
  for (let i = 0; i < raw.length; i++) out[i] = raw.charCodeAt(i);
  return out;
}

// Locked by the game before it's sent (a 1, 12 bytes of nonce, what's locked, 16 of tag): a player's name
// is never kept here readable, not even by a game that forgot to lock it. A bag names nobody
function locked(kind, data) {
  if (kind !== 'bag' && (data.length < 30 || data[0] !== 1)) throw bad("data isn't locked");
  return data;
}

// A course is never named here, not even by its number on the map: a round's key is its time and a scrambled
// number, a course's just that. One that still says more is refused
const SCRAMBLED = '[0-9a-f]{32}';
const KEYS = { round: new RegExp(`^\\d{8}-\\d{6}-${SCRAMBLED}$`), course: new RegExp(`^${SCRAMBLED}$`) };
function keyOf(kind, v) {
  const key = text(v, 'key', 200, 1);
  if (KEYS[kind] && !KEYS[kind].test(key)) throw bad("key isn't right");
  return key;
}

// What a new account, or an account's new code, opens with
export function readOpening(body) {
  const token = isObject(body) && readToken(body.token);
  if (!token) throw bad("token isn't right");
  if (typeof body.box !== 'string' || !/^[A-Za-z0-9+/]{40,200}={0,2}$/.test(body.box)) throw bad("box isn't right");
  return { token, box: body.box };
}

const MAX_TIME = 8_640_000_000_000_000;

function results(v) {
  if (!isObject(v)) throw bad('a round needs its result');
  if (!Array.isArray(v.players) || !v.players.length || v.players.length > LIMITS.players) throw bad("result.players isn't right");
  const round = {
    course: keyOf('course', v.course),   // (scrambled the same way for everyone who plays it)
    started: whole(v.started, 'result.started', 0, MAX_TIME),
    format: text(v.format, 'result.format', 40, 1),
    finished: flag(v.finished, 'result.finished'),
    gimmes: flag(v.gimmes, 'result.gimmes'),
    auto_putt: flag(v.autoPutt, 'result.autoPutt'),
    boost: flag(v.boost, 'result.boost'),
  };
  return v.players.map((p, seat) => {
    if (!isObject(p)) throw bad("result.players isn't right");
    return {
      ...round, seat,
      player: text(p.id, 'player.id', 100),
      tee: text(p.tee, 'player.tee', 60),
      holes: whole(p.holes, 'player.holes', 0, 100),
      strokes: whole(p.strokes, 'player.strokes', 0, 10_000),
      par: whole(p.par, 'player.par', 0, 1000),
      handicap: number(p.handicap, 'player.handicap', -100, 100),
    };
  });
}

// A push's body -> its items, checked: { kind, key, changed, deleted, data (bytes or null), results }.
// now: a PC whose clock is ahead can't date a change in the future, and so win over every later one
export function readPush(body, now) {
  if (!isObject(body) || !Array.isArray(body.items) || !body.items.length) throw bad('items is missing');
  if (body.items.length > LIMITS.push) throw bad(`at most ${LIMITS.push} items at once`);
  const seen = new Set();
  return body.items.map(it => {
    if (!isObject(it) || !KINDS.includes(it.kind)) throw bad("kind isn't right");
    const key = keyOf(it.kind, it.key);
    const id = `${it.kind}/${key}`;
    if (seen.has(id)) throw bad('the same item twice');
    seen.add(id);
    const deleted = it.deleted === undefined ? false : !!flag(it.deleted, 'deleted');
    return {
      kind: it.kind, key, deleted,
      changed: Math.min(whole(it.changed, 'changed', 0, MAX_TIME), now),
      data: deleted ? null : locked(it.kind, bytes(it.data)),
      results: it.kind === 'round' && !deleted ? results(it.result) : [],
    };
  });
}
