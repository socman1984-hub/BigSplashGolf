// Shapes that came from an aerial photo, left out of a course that's shared and found again where it's built.
//
// The photos aren't ours to pass on, and whether outlines found in them by software are isn't clear: so a course shared
// with everyone goes without those, and with a note of each instead - its kind and one point on it (real.leftOut:
// [{ kind, at: [x, z], sea?, flow?, penalty? }]; penalty: its penalty area went with it). The PC that gets it downloads its own photos and traces what the map lacks, as
// it does for any course (lib/builder.js), and what it found where a note says goes in the course (server.js runShared).
//
// The game leaves them out itself as it packs a course (OTGCourseFile.cpp LeaveOutPhotoShapes): the same rules as here.

import { byHand } from '../public/js/streams.js';

const near = (a, b, r) => (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 <= r * r;
const mean = (pts) => [0, 1].map((k) => pts.reduce((s, p) => s + p[k], 0) / pts.length);
export const inside = (pts, [x, z]) => {
  let is = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [ax, az] = pts[i], [bx, bz] = pts[j];
    if (az > z !== bz > z && x < ((bx - ax) * (z - az)) / (bz - az) + ax) is = !is;
  }
  return is;
};
// How far a point is from an outline (0: inside it)
export function away(pts, q) {
  if (inside(pts, q)) return 0;
  let best = Infinity;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [ax, az] = pts[j], dx = pts[i][0] - ax, dz = pts[i][1] - az, l = dx * dx + dz * dz;
    const t = l ? Math.min(1, Math.max(0, ((q[0] - ax) * dx + (q[1] - az) * dz) / l)) : 0;
    best = Math.min(best, Math.hypot(q[0] - ax - t * dx, q[1] - az - t * dz));
  }
  return best;
}
// The same outline (a cut-out round it, its penalty area): most of its points are the other's
const SAME = 0.6;
const sameOutline = (pts, of) => pts.length >= 3 && pts.filter((p) => of.some((q) => near(p, q, SAME))).length >= pts.length * 0.8;
const okShape = (s) => Array.isArray(s?.pts) && s.pts.length >= 3;
const spot = (h) => (h?.coords || []).map((c) => [c.x, c.z]);

// Did a photo give this shape its outline? Traced by the builder (src photo), or found where the player clicked or
// changed by them since (photo; before that was kept, how sure the tracing was still says so: a generated one has 0);
// the sea; a stream's banks, unless the player changed the stream by hand; a car park the editor found
export const fromPhoto = (kind, s) => s?.src === 'photo' || s?.photo === true || (s?.src === 'user' && s.conf > 0)
  || (kind === 'water' && (s?.sea === true || (s?.banks === true && !byHand(s)))) || (kind === 'parking' && s?.auto === true);

// (a stream's outline goes down one bank and up the other: halfway between them, halfway along)
export const pointOf = (s) => {
  const n = s.pts.length, a = s.pts[Math.floor(n / 4)], b = s.pts[n - 1 - Math.floor(n / 4)];
  return (s.flow ? [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2] : mean(s.pts)).map(Math.round);
};

// Taken out of { course, real }, which is changed, and noted in real.leftOut. Returns how many
export function leaveOut({ course, real }) {
  if (!real?.features) return 0;
  const notes = [], gone = [];
  for (const [kind, list] of Object.entries(real.features)) {
    real.features[kind] = list.filter((s) => {
      if (!fromPhoto(kind, s)) return true;
      if (!okShape(s)) return false;
      const note = s.hole ? null : { kind, at: pointOf(s), ...(s.sea ? { sea: true } : {}), ...(s.flow ? { flow: true } : {}) };
      gone.push({ pts: s.pts, note });
      if (note) notes.push(note);
      return false;
    });
  }
  // (and what was drawn round them with the same outline)
  for (const [kind, list] of Object.entries(real.features)) real.features[kind] = list.filter((s) => !(s.hole && okShape(s) && gone.some((g) => sameOutline(s.pts, g.pts))));
  if (Array.isArray(course?.Hazards)) course.Hazards = course.Hazards.filter((h) => {
    const g = gone.find((x) => sameOutline(spot(h), x.pts));
    if (g?.note) g.note.penalty = true;
    return !g;
  });
  if (notes.length) real.leftOut = notes;
  return notes.length;
}

const REACH = { green: 25, tee: 25, fairway: 60, bunker: 10, water: 40 };   // (m: how far off the same one may be found)
const MOST = 5000;

// built: { course, real } as built here from the map and this PC's own photos. laid: the shared course's, which gets the
// shapes its notes are about. Returns { found, lost } notes
export function findAgain(built, laid, notes) {
  let found = 0, lost = 0;
  const put = new Set(), out = laid.real.features ??= {};
  const add = (kind, s, penalty) => {
    if (!put.has(s)) { put.add(s); (out[kind] ??= []).push(s); }
    // (its penalty area only if that was left out too: a stream's is often the map's own line, and came with the course)
    if (penalty && !s.hole && Array.isArray(laid.course?.Hazards))
      for (const h of built.course?.Hazards || []) if (!put.has(h) && sameOutline(spot(h), s.pts)) { put.add(h); laid.course.Hazards.push(h); }
  };
  // (its own shapes, as they came: nothing found goes over one)
  const own = Object.fromEntries(Object.entries(out).map(([k, l]) => [k, l.filter((s) => okShape(s) && !s.hole)]));
  // (nor the map's own of a stream they changed by hand, where it was before)
  const moved = (own.water || []).filter((s) => s.flow && Array.isArray(s.orig) && s.orig.length >= 3);
  for (const n of (Array.isArray(notes) ? notes : []).slice(0, MOST)) {
    if (!Array.isArray(n?.at) || !n.at.every(Number.isFinite) || n.at.length !== 2) continue;
    const list = Object.hasOwn(REACH, n.kind) ? (built.real.features?.[n.kind] || []).filter(okShape) : [];
    if (n.sea) {
      const sea = list.filter((s) => s.sea);
      for (const s of sea) add('water', s, n.penalty);
      if (sea.length) found++; else lost++;
      continue;
    }
    let best = null, far = REACH[n.kind];
    for (const s of list) {
      if (s.hole || s.sea || !!s.flow !== !!n.flow || (s.flow && moved.some((m) => inside(m.orig, pointOf(s))))) continue;
      const d = away(s.pts, n.at);
      if (d < far || (d === far && !best)) { best = s; far = d; }
    }
    if (!best || (!put.has(best) && (own[n.kind] || []).some((s) => inside(s.pts, mean(best.pts))))) { lost++; continue; }
    add(n.kind, best, n.penalty);
    found++;
    if (n.kind === 'green') pinsOn(best, n.at, built.course, laid.course);
  }
  return { found, lost };
}

// The green found here can be a little different from the sharer's: a pin off it goes where this PC would have put it
function pinsOn(green, at, built, laid) {
  const centre = (h) => h?.Tees?.find((t) => t?.TeeType === 'GreenCenterPoint')?.Position;
  const nearest = (c) => {
    let best = null, far = 30;
    for (const h of c?.Holes || []) { const p = centre(h), d = p ? Math.hypot(p.x - at[0], p.z - at[1]) : Infinity; if (d < far) { best = h; far = d; } }
    return best;
  };
  const theirs = nearest(laid), ours = nearest(built);
  if (!theirs || !ours) return;
  const off = (p) => !p || away(green.pts, [p.x, p.z]) > 0;
  if (off(centre(theirs)) && !off(centre(ours))) Object.assign(centre(theirs), centre(ours));
  for (const p of theirs.Pins || []) {
    const q = (ours.Pins || []).find((x) => x?.Day === p?.Day)?.Position;
    if (p?.Position && off(p.Position) && !off(q)) p.Position = { ...q };
  }
}
