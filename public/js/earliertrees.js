// The trees round shapes the player changed. Which trees stand where is worked out from the outlines each time
// a course is put in the game, so moving a creek or a tee used to bring in trees nobody had seen: on the ground
// it left, or a small one in place of a tall one it covered. So they're chosen by the outlines as they were
// before the changes (each keeps its own, "orig"), and the changed outlines only take trees away. A tree the
// course already has stays either way: was, its trees in the game, or its sharer's (test/earliertrees-test.js).

const far = (a, b) => a.length !== b.length || a.some((p, i) => Math.hypot(p[0] - b[i][0], p[1] - b[i][1]) > 0.05);
const moved = (orig, pts) => Array.isArray(orig) && orig.length >= 3 && far(orig, pts);

// The course as it was before its shapes were changed: { data, real } for buildCourse. Null: none was
export function beforeChanges(data, real) {
  if (!real?.features) return null;
  let any = false;
  const features = Object.fromEntries(Object.entries(real.features).map(([kind, list]) => [kind, !Array.isArray(list) ? list : list.flatMap((f) => {
    if (moved(f.orig, f.pts)) { any = true; return [{ ...f, pts: f.orig }]; }
    if (f.src === 'user' && !f.orig) { any = true; return []; }   // (drawn: it wasn't there)
    return [f];
  })]));
  if (!any) return null;
  const Hazards = (data.Hazards || []).map((h) => (h.coords?.length > 2 && moved(h.orig, h.coords.map((c) => [c.x, c.z]))
    ? { ...h, coords: h.orig.map(([x, z]) => ({ ...h.coords[0], x, z })) } : h));
  return { data: { ...data, Hazards }, real: { ...real, features } };
}

// Is there one of these ([x, z]) within d metres (3.1 at most)?
function finder(list) {
  const cells = new Map(), key = (i, j) => `${i},${j}`;
  for (const p of list) { const k = key(Math.floor(p[0] / 4), Math.floor(p[1] / 4)); if (!cells.has(k)) cells.set(k, []); cells.get(k).push(p); }
  return (x, z, d) => {
    const i = Math.floor(x / 4), j = Math.floor(z / 4);
    for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) for (const p of cells.get(key(i + a, j + b)) || []) if (Math.hypot(p[0] - x, p[1] - z) <= d) return true;
    return false;
  };
}
const SAME = 0.15, MOVED = 3.1;   // (m: a trunk on a path or in water is put up to 3 m off, so it's in the game there)

// Does the course have this tree already? was: its trees ([[x, z, ...]], null: not known). known: every tree found
// (by the outlines now and before), so one of was that is none of them is one put off a path
export function hadTree(was, known) {
  if (!was) return () => false;
  const at = finder(was), one = finder(known.map((t) => [t.x, t.z])), put = finder(was.filter((p) => !one(p[0], p[1], SAME)));
  return (t) => at(t.x, t.z, SAME) || put(t.x, t.z, MOVED);
}

// now, before: the trees found by the outlines as they are and as they were ({ x, z, h, r }).
// shared: was is its sharer's list, which leaves out the trees found in the photo. allowed(x, z): may one stand there now? Returns { trees, dropped }
export function keepTrees({ now, before, was = null, shared = false, allowed }) {
  const key = (t) => `${t.x},${t.z}`, old = new Set(before.map(key)), today = new Set(now.map(key)), had = hadTree(was, [...now, ...before]);
  const trees = [], dropped = [];
  for (const t of now) (t.user || old.has(key(t)) || had(t) ? trees : dropped).push(t);   // (user: the player planted it)
  // (one a dropped tree had taken the place of)
  for (const t of before) {
    if (t.user || today.has(key(t)) || (was && !had(t) && !(shared && t.photo)) || !allowed(t.x, t.z)) continue;
    if (!trees.some((o) => Math.hypot(o.x - t.x, o.z - t.z) < Math.max(4, o.r, o.h * 0.3))) trees.push(t);
  }
  return { trees, dropped };
}
