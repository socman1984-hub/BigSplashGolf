// Water the player changed by hand in the course editor, kept when the course is updated from the map (server.js
// updateCourse, lib/builder.js): the map's own of it stays out. A pond taken out altogether isn't known here, so the
// map's comes back.

import { byHand } from '../public/js/streams.js';
import { away, inside } from './photoshapes.js';

const mean = (pts) => [0, 1].map((k) => pts.reduce((s, p) => s + p[k], 0) / pts.length);
const ok = (s) => Array.isArray(s?.pts) && s.pts.length >= 3;

// Of a course's water, what to keep: the ponds changed by hand, and where a stream was, all its streams (their pieces
// join up, and the map's are cut elsewhere), with the islands in them
export function handWater(water) {
  const all = (water || []).filter((s) => ok(s) && !s.sea), hand = all.filter((s) => !s.hole && byHand(s)), streams = hand.some((s) => s.flow);
  const keep = all.filter((s) => !s.hole && (hand.includes(s) || (streams && s.flow)));
  return [...keep, ...all.filter((s) => s.hole && keep.some((k) => inside(k.pts, mean(s.pts))))];
}

// The map's water with that in place of its own. null: nothing was kept
export function layWater(mapped, keep) {
  if (!keep?.length) return null;
  const outlines = keep.filter((s) => !s.hole).flatMap((s) => [s.pts, ...(ok({ pts: s.orig }) ? [s.orig] : [])]);
  // (the map's own of it: a good part of its outline lies in or along what's kept, or where that was before)
  const same = (s) => s.pts.filter((p) => outlines.some((o) => away(o, p) < 3)).length > s.pts.length * 0.4;
  const out = mapped.filter((s) => !s.hole && ok(s) && same(s)), gone = new Set(out);
  for (const h of mapped) if (h.hole && ok(h) && out.some((s) => inside(s.pts, mean(h.pts)))) gone.add(h);
  return { list: [...mapped.filter((s) => !gone.has(s)), ...keep], kept: keep.filter((s) => !s.hole).length };
}
