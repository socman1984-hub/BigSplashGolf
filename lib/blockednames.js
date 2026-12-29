// Course names the game doesn't use: owners who have acted over theirs (lib/blocked-course-names.json,
// what's on it and why: design/blocked-course-names.md). The game checks names the same way, from the same
// file (OTGBlockedNames.cpp): change one and change the other - test/blockednames.json is run by both.
//
// A name is blocked when it has one of the list's phrases in it, however it's spaced, dotted or accented,
// with numbers added or standing for letters, or a letter or two out; or when the course is on the list by its
// place on the map and the name is still its own there ("Old Course" is only St Andrews' at St Andrews), or
// what the map calls it now: anyone can change that (Pebble Beach was "Us open" for a while).
// A course that isn't on the list keeps the name the map gives it: many ordinary clubs are called St Andrews.
import fs from 'node:fs';

export const LIST = JSON.parse(fs.readFileSync(new URL('./blocked-course-names.json', import.meta.url), 'utf8'));
const letters = new Map();
for (const [to, from] of Object.entries(LIST.letters)) for (const c of from) letters.set(c, to);
const SWAPS = { 0: 'o', 1: 'l', 3: 'e', 4: 'a', 5: 's', 7: 't', 8: 'b' };
const FILLER = new Set(LIST.filler);

// A name as plain words, without its digits, or with them read as the letters they look like
export function wordsOf(name, swap = false) {
  let s = '';
  for (const c of String(name || '').normalize('NFC').toLowerCase()) {
    if (/[a-z]/.test(c)) s += c;
    else if (/[0-9]/.test(c)) s += swap ? SWAPS[c] || '' : '';
    else if (letters.has(c)) s += letters.get(c);
    else if (!"'’‘`´.".includes(c)) s += ' ';
  }
  // (T P C: the one word)
  const out = [];
  let run = false;
  for (const w of s.split(' ').filter(Boolean)) {
    if (w.length === 1 && run) out[out.length - 1] += w; else out.push(w);
    run = w.length === 1;
  }
  return out.map((w) => (w === 'saint' ? 'st' : w));
}

// How many letters apart (added, missing, changed, or two swapped over)
export function apart(a, b) {
  const d = Array.from({ length: a.length + 1 }, (_, i) => [i, ...Array(b.length).fill(0)]);
  for (let j = 0; j <= b.length; j++) d[0][j] = j;
  for (let i = 1; i <= a.length; i++) for (let j = 1; j <= b.length; j++) {
    d[i][j] = Math.min(d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
    if (i > 1 && j > 1 && a[i - 1] === b[j - 2] && a[i - 2] === b[j - 1]) d[i][j] = Math.min(d[i][j], d[i - 2][j - 2] + 1);
  }
  return d[a.length][b.length];
}
const slack = (n) => (n >= 11 ? 2 : n >= 7 ? 1 : 0);

function has(words, phrase) {
  const p = phrase.replace(/ /g, ''), most = phrase.split(' ').length + 2;
  // (short ones only as a word, or the start of one: TPCSawgrass)
  if (p.length <= 4 && words.some((w) => w.startsWith(p))) return true;
  // (run together with something else: MyPebbleBeach. Not st andrews, which is in West Andrews)
  if (p.length >= 9 && !phrase.startsWith('st ') && words.join('').includes(p)) return true;
  for (let i = 0; i < words.length; i++) {
    let w = '';
    for (let j = i; j < words.length && j < i + most; j++) {
      w += words[j];
      if (w === p || (Math.abs(w.length - p.length) <= slack(p.length) && apart(w, p) <= slack(p.length))) return true;
    }
  }
  return false;
}

const keyOf = (type, id) => (type && id != null ? `${String(type)[0]}${id}` : '');
const both = (name) => [wordsOf(name), wordsOf(name, true)];
const hits = (name) => LIST.phrases.filter(([p]) => both(name).some((w) => has(w, p)));
const core = (words) => words.filter((w) => !FILLER.has(w)).join('');

// Why a name can't be used ({ owner }), or null when it can. The course's place on the map (osmType, osmId)
// and the name it has there, where they're known.
export function blockedName(name, { osmType, osmId, mapName } = {}) {
  const key = keyOf(osmType, osmId), listed = LIST.courses[key];
  let found = hits(name);
  if (!listed && found.length) {
    const kept = LIST.keep[key];
    const own = new Set(hits(kept || mapName || '').filter(([, , always]) => kept || !always).map(([p]) => p));
    found = found.filter(([p]) => !own.has(p));
  }
  if (found.length) return { owner: LIST.owners[found[0][1]].name };
  if (listed) {
    for (const w of both(name)) for (const n of [...listed.names, ...(mapName ? [mapName] : [])]) {
      const own = wordsOf(n), c = core(w), o = core(own);
      if (has(w, own.join(' ')) || (c && (c === o || (o.length >= 6 && apart(c, o) <= 1)))) return { owner: LIST.owners[listed.owner].name };
    }
  }
  return null;
}

export const renameText = (bad, names) => `This course needs another name: the game doesn't use names like ${bad.owner}'s. ${names.length ? `You could call it ${names.slice(0, 3).join(', ')}, or anything else that isn't close to theirs.` : 'Pick one that isn\'t close to theirs.'}`;

// Names to offer instead (each one good): the list's own for a course on it, or from the town it's in
export function suggestNames({ osmType, osmId, mapName, location } = {}) {
  const listed = LIST.courses[keyOf(osmType, osmId)];
  const town = String(location || '').split(',').map((s) => s.trim()).find((s) => s && !/\d|\b(road|street|drive|lane|avenue|boulevard|way|trail|parkway|rd|st|dr|ln|ave|blvd)\.?$/i.test(s));
  const all = [
    ...(listed ? [listed.use, ...LIST.owners[listed.owner].more] : []),
    ...(!listed && town ? LIST.town.map((t) => t.replace('%', town)) : []),
    ...LIST.any,
  ];
  return [...new Set(all)].filter((n) => !blockedName(n, { osmType, osmId, mapName })).slice(0, 4);
}
