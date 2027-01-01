// A course's car parks, for the player's AI assistant (lib/coursemcp.js: set_parking): the map's
// (OpenStreetMap, lib/parking.js) or, once any has been changed, the course's own, which the course editor
// draws too (real.json features.parking, as FOTGCourseSource::SaveBody writes them).

import fs from 'node:fs';
import path from 'node:path';

const r1 = (v) => Math.round(v * 10) / 10;
export const SURFACES = ['asphalt', 'concrete', 'gravel', 'grass'];
const open = (pts) => (pts.length > 3 && Math.hypot(pts[0][0] - pts.at(-1)[0], pts[0][1] - pts.at(-1)[1]) < 0.05 ? pts.slice(0, -1) : pts);

// [{ pts, surface, ... }], each outline once round
export function lotsOf(satDir, real) {
  let l = real?.features?.parking;
  if (!Array.isArray(l)) { try { l = JSON.parse(fs.readFileSync(path.join(satDir, 'parking.json'), 'utf8')).lots; } catch { l = []; } }
  return (l || []).filter((p) => p?.pts?.length >= 3).map((p) => ({ ...p, pts: open(p.pts), surface: p.surface || 'asphalt' }));
}
export const areaOf = (pts) => Math.abs(pts.reduce((n, [x, z], i) => { const [u, v] = pts[(i + 1) % pts.length]; return n + x * v - u * z; }, 0)) / 2;
export function middleOf(pts) {
  let a = 0, x = 0, z = 0;
  pts.forEach(([x0, z0], i) => { const [x1, z1] = pts[(i + 1) % pts.length], c = x0 * z1 - x1 * z0; a += c; x += (x0 + x1) * c; z += (z0 + z1) * c; });
  return Math.abs(a) < 1e-6 ? { x: pts[0][0], z: pts[0][1] } : { x: r1(x / (3 * a)), z: r1(z / (3 * a)) };
}
// Two edges of an outline crossing: it isn't the outline of anything
export function crosses(pts) {
  const side = (a, b, c) => Math.sign((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])), n = pts.length;
  for (let i = 0; i < n; i++) for (let j = i + 2; j < n; j++) {
    if (i === 0 && j === n - 1) continue;
    const a = pts[i], b = pts[i + 1], c = pts[j], d = pts[(j + 1) % n];
    if (side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0) return true;
  }
  return false;
}
// How much two outlines share, 0 to 1 (1: the same ground), by points a metre or so apart
export function shared(a, b, inside) {
  const all = [...a, ...b], lo = [0, 1].map((k) => Math.min(...all.map((p) => p[k]))), hi = [0, 1].map((k) => Math.max(...all.map((p) => p[k])));
  const step = Math.max(0.5, Math.max(hi[0] - lo[0], hi[1] - lo[1]) / 120);
  let both = 0, any = 0;
  for (let x = lo[0] + step / 2; x < hi[0]; x += step) for (let z = lo[1] + step / 2; z < hi[1]; z += step) {
    const p = inside(a, x, z), q = inside(b, x, z);
    if (p && q) both++;
    if (p || q) any++;
  }
  return any ? both / any : 0;
}
