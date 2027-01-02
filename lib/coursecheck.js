// A shared course (.otgcourse) comes from someone else, so it's checked before anything is made of it: that it is
// a course, that its map source is one, and that nothing in it is of a size or kind no course has. The game does
// the same before it writes any of it (OTGCourseCheck.cpp); this is for what reaches the helper. test/coursefile.json
// has the cases both are tried on: change the two together.
//
// Fields it doesn't know are let through, within the same limits, so a file from a newer version still loads.

export const LIMITS = {
  bytes: 32 * 1024 * 1024,   // (a real one is about 1 MB)
  values: 2_000_000,         // (the biggest here has 64,000)
  depth: 24,                 // (7)
  text: 1000,                // a text's length, but for the packed heights
  key: 300,
  name: 200,
  holes: 72,
  place: 100_000,            // metres from the course's middle
  listed: 1_000_000,         // a number in a list
  number: 1e15,
};
const PLACES = new Set(['x', 'y', 'z', 'ax', 'ay', 'az', 'bx', 'by', 'bz']);
const LISTS = ['trees', 'treeRows', 'userTrees', 'treeAreas', 'tallGrass', 'removedTrees', 'removedRoads', 'rocks', 'beds', 'pineStraw', 'leftOut', 'treesThere'];

const isObject = (v) => v !== null && typeof v === 'object' && !Array.isArray(v);
const none = (v) => v === undefined || v === null;

// Before it's read as JSON: how deep and how many, so reading it can't use up the memory or the stack
function scan(text) {
  if (text.length > LIMITS.bytes) return 'is too big';
  let depth = 0, values = 1, quoted = false;
  for (let i = 0; i < text.length; i++) {
    const c = text.charCodeAt(i);
    if (quoted) { if (c === 92) i++; else if (c === 34) quoted = false; continue; }
    if (c === 34) quoted = true;
    else if (c === 91 || c === 123) { if (++depth > LIMITS.depth) return 'is nested too deep'; values++; }
    else if (c === 93 || c === 125) depth--;
    else if (c === 44 && ++values > LIMITS.values) return 'has too much in it';
  }
  return null;
}

function anywhere(v, key, listed) {
  if (typeof v === 'number') {
    const most = PLACES.has(key) && !listed ? LIMITS.place : listed ? LIMITS.listed : LIMITS.number;
    return Number.isFinite(v) && Math.abs(v) <= most ? null : `has a number that can't be right (${key})`;
  }
  if (typeof v === 'string') return textOk(v, LIMITS.text) ? null : `has a text that can't be right (${key})`;
  if (Array.isArray(v)) {
    for (const x of v) { const bad = anywhere(x, key, true); if (bad) return bad; }
    return null;
  }
  if (!isObject(v)) return null;
  for (const [k, x] of Object.entries(v)) {
    if (k.length > LIMITS.key || k === '__proto__') return 'has a field that can\'t be right';
    const bad = anywhere(x, k, false);
    if (bad) return bad;
  }
  return null;
}
// (tabs and line ends are fine)
const textOk = (v, most) => v.length <= most && !/[\u0000-\u0008\u000b\u000c\u000e-\u001f\u007f]/.test(v);

const between = (v, lo, hi) => typeof v === 'number' && v >= lo && v <= hi;
const nameOk = (v) => none(v) || (typeof v === 'string' && v.length <= LIMITS.name);

function badCourse(c) {
  if (!nameOk(c.CourseName) || !nameOk(c.Location)) return 'has a name that can\'t be right';
  if (!none(c.CourseLat) && !between(c.CourseLat, -90, 90)) return 'isn\'t anywhere on the map';
  if (!none(c.CourseLong) && !between(c.CourseLong, -180, 180)) return 'isn\'t anywhere on the map';
  if (!Array.isArray(c.Holes) || c.Holes.length > LIMITS.holes || !c.Holes.every(isObject)) return 'has holes that can\'t be right';
  if (!none(c.Hazards) && !(Array.isArray(c.Hazards) && c.Hazards.every(isObject))) return 'has hazards that can\'t be right';
  const b = c.GolfSimBuilder;
  if (!isObject(b)) return 'has no map source to build it from';
  const mapped = ['way', 'relation', 'node'].includes(b.osmType) && Number.isInteger(b.osmId) && b.osmId > 0;
  const lost = b.osmType === 'lost' && typeof b.osmId === 'string' && /^[a-z0-9][a-z0-9-]{0,63}$/.test(b.osmId);
  if (!mapped && !lost) return 'has no map source to build it from';
  if (!none(b.group) && typeof b.group !== 'string') return 'has a map source that can\'t be right';
  if (!none(b.farKm) && typeof b.farKm !== 'number') return 'has a map source that can\'t be right';
  if (!none(b.area) && !isObject(b.area)) return 'has a map source that can\'t be right';
  if (!none(b.frame)) {
    const f = b.frame;
    if (!isObject(f) || !between(f.lat0, -90, 90) || !between(f.lon0, -180, 180)) return 'isn\'t anywhere on the map';
    // (its middle on the map, a few hundred metres from it at most: another place would lay its holes there)
    if (between(c.CourseLat, -90, 90) && between(c.CourseLong, -180, 180) && (Math.abs(f.lat0 - c.CourseLat) > 0.5 || Math.abs(f.lon0 - c.CourseLong) > 0.5)) return 'is in two places at once';
  }
  return null;
}

const isLine = (p) => Array.isArray(p) && p.every((q) => Array.isArray(q) && q.length >= 2 && typeof q[0] === 'number' && typeof q[1] === 'number');
const shapesOk = (l) => Array.isArray(l) && l.every((s) => isObject(s) && (none(s.pts) || isLine(s.pts)));

function badReal(r) {
  if (!none(r.features) && !(isObject(r.features) && Object.values(r.features).every(shapesOk))) return 'has shapes that can\'t be right';
  for (const k of LISTS) if (!none(r[k]) && !Array.isArray(r[k])) return `has a list that can't be right (${k})`;
  for (const k of ['treeAreas', 'tallGrass', 'pineStraw']) if (!none(r[k]) && !shapesOk(r[k])) return `has a list that can't be right (${k})`;
  if (!none(r.buildingTypes) && !isObject(r.buildingTypes)) return 'has a list that can\'t be right (buildingTypes)';
  if (!none(r.source) && !(isObject(r.source) && ['osm', 'elevation'].every((k) => none(r.source[k]) || typeof r.source[k] === 'string'))) return 'has a source that can\'t be right';
  if (!none(r.geo) && !(isObject(r.geo) && ['lat', 'lon'].every((k) => Array.isArray(r.geo[k]) && r.geo[k].length === 3 && r.geo[k].every((n) => between(n, -180, 180))))) return 'isn\'t anywhere on the map';
  if (!none(r.heights) && !(isObject(r.heights) && typeof r.heights.data === 'string')) return 'has heights that can\'t be right';
  return null;
}

// What's wrong with a shared course already read ({ course, real, ... }), to follow "This shared course ". null: nothing
export function badShared(j) {
  if (!isObject(j) || !isObject(j.course)) return 'isn\'t a course';
  if (!none(j.real) && !isObject(j.real)) return 'has shapes that can\'t be right';
  // (the heights are one long text, and checked as they're unpacked: lib/sharedheights.js)
  const rest = isObject(j.real?.heights) ? { ...j, real: { ...j.real, heights: { ...j.real.heights, data: '' } } } : j;
  return badCourse(j.course) || (j.real ? badReal(j.real) : null) || anywhere(rest, '', false);
}

// A shared course's text read and checked: throws, in words for the player, when it isn't right
export function readShared(text) {
  const fail = (why) => new Error(`This shared course ${why}, so it wasn't built`);
  let bad = scan(text), j;
  if (bad) throw fail(bad);
  try { j = JSON.parse(text); } catch { throw fail('can\'t be read'); }
  bad = badShared(j);
  if (bad) throw fail(bad);
  return j;
}
